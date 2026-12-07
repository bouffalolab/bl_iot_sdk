#!/usr/bin/env python3
"""BL702 SerialOTA host tool (v2, text command protocol).

Accepts either the DevCube OTA artifact (FW_OTA.bin.xz.ota) or the raw SDK
build output. For a raw build output, `bflb_iot_tool --build` generates the
compressed OTA artifact in the standard DevCube output directory. The OTA
container plus its 32-byte SHA256 is transferred as base64 CLI commands:

    serial_ota <total>      start / resume   -> OTA_READY <total> <offset>
    ota_data <base64>       append chunk     -> OTA_ACK <offset> / OTA_ERR ...
    ota_end                 verify+switch    -> OTA_DONE (device reboots)
    ota_abort               abort session    -> OTA_ABORTED

The device tracks progress; on (re)start the host resumes from the reported
offset. All replies are line-oriented text; any unrelated console output is
skipped by keyword scanning, so other tasks' prints cannot break the
transfer.

usage:
  serial_ota_host.py [--chip bl702] [port] <demo_master.bin | FW_OTA.bin.xz.ota> [baudrate]
  serial_ota_host.py --chip bl602 [port] <demo_slave.bin>

[port] is optional: the BL702 dual-CDC ports are auto-detected by USB
identity PRODUCT ffff/ffff/200 ("CDC Virtual ComPort", BLIOT):
  USB interface 1.0 -> CDC1 console   (e.g. ttyACM0)
  USB interface 1.2 -> CDC2 bridge/OTA (e.g. ttyACM2)
tty numbers change across reboots, so an explicit port is only honored
when it really belongs to this device (checked via its USB interface).
"""
import sys, time, os, glob, hashlib, argparse, subprocess, base64, lzma
import serial

DEVCUBE = '/home/weiyin/workspace/tools/BouffaloLabDevCube-v1.9.0'
BL702_DIR = DEVCUBE + '/chips/bl702'
BL602_DIR = DEVCUBE + '/chips/bl602'
DEFAULT_PT = BL702_DIR + '/partition/partition_cfg_2M_boot2_isp.toml'
DEFAULT_BOOT2 = BL702_DIR + '/builtin_imgs/boot2_isp_bl702_v6.6.2/boot2_isp_release.bin'
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
OTBR_APP_DIR = os.path.dirname(SCRIPT_DIR)         # .../bl702_demo_otbr
DEFAULT_DTS = os.path.join(OTBR_APP_DIR, 'bl702_demo_otbr', 'bl702.dts')
DEFAULT_DTS_602 = os.path.join(OTBR_APP_DIR, '..', 'sdk_app_throughput',
                               'bl602_slave', 'demo_slave', 'bl602.dts')
DEFAULT_PT_602 = BL602_DIR + '/partition/partition_cfg_1M.toml'
DEFAULT_BOOT2_602 = BL602_DIR + '/builtin_imgs/boot2_isp_bl602_v6.6.2/boot2_isp_release.bin'

B64_CHUNK = 1425         # raw bytes per ota_data (-> 1900 b64 chars, fits LINE_MAX 2048)
RETRIES = 5
TIMEOUT = 3.0

def crc16(data, crc=0xFFFF):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc

def build_bootinfo(fw_path, args):
    cmd = [
        DEVCUBE + '/bflb_iot_tool-ubuntu', '--chipname', 'bl702',
        '--build', '--xtal', '32M', '--dts', args.dts, '--pt', args.pt,
        '--boot2', args.boot2, '--firmware', os.path.abspath(fw_path),
    ]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
    if r.returncode != 0:
        print('bflb_iot_tool --build failed:')
        print(out_tail(r))
        sys.exit(1)
    bi = BL702_DIR + '/img_create_iot/bootinfo.bin'
    if not os.path.exists(bi):
        print('bootinfo.bin not generated; tool output tail:')
        print(out_tail(r))
        sys.exit(1)
    return open(bi, 'rb').read()

def out_tail(r, n=800):
    return ((r.stdout or '') + (r.stderr or ''))[-n:]

def load_image(path, bootinfo, build_args):
    data = open(path, 'rb').read()
    if data[:16] == b'BL60X_OTA_Ver1.0':
        xlen = int.from_bytes(data[20:24], 'little')
        i = data.find(b'\xfd7zXZ\x00')
        if i < 0:
            print('no xz payload found in OTA container')
            sys.exit(1)
        plain = lzma.decompress(data[i:i+xlen])
        print('OTA container: xz %d B -> image %d B' % (xlen, len(plain)))
        return plain
    if bootinfo is None:
        bootinfo = build_bootinfo(path, build_args)
    if len(bootinfo) != 176:
        print('bootinfo header must be 176 bytes, got %d' % len(bootinfo))
        sys.exit(1)
    img = bootinfo + b'\xFF' * (4096 - len(bootinfo)) + data
    if len(img) % 16:
        img += b'\x00' * (16 - len(img) % 16)
    return img

def load_xz_ota_body(path):
    """Extract the XZ body from DevCube's 512-byte OTA container.

    The device OTA partition stores the body, not the transport header. The
    bootloader uses the partition length and the XZ body metadata to process
    the update on reboot.
    """
    data = open(path, 'rb').read()
    if len(data) < 512:
        print('OTA container is shorter than the 512-byte header')
        sys.exit(1)
    body_len = int.from_bytes(data[20:24], 'little')
    body = data[512:512 + body_len]
    if len(body) != body_len:
        print('OTA container body is truncated: expected %d, got %d' %
              (body_len, len(body)))
        sys.exit(1)
    if body[:6] != b'\xfd7zXZ\x00':
        print('OTA container body is not an XZ stream')
        sys.exit(1)
    header_sha = data[64:96]
    actual_sha = hashlib.sha256(body).digest()
    if header_sha != actual_sha:
        print('OTA container body SHA256 mismatch')
        sys.exit(1)
    return body

class Console:
    def __init__(self, ser):
        self.ser = ser
        self.buf = b''

    def cmd(self, text):
        self.ser.write((text + '\n').encode())

    def wait_line(self, prefix, timeout):
        """Wait for a line containing prefix; returns the line from the
        token onward.  The reply may carry the CLI prompt ('# OTA_ARMED')
        or sit after 602 bridge noise ('send heartbeat'), so match on the
        token anywhere in the line."""
        end = time.time() + timeout
        self.ser.timeout = 0.1
        while time.time() < end:
            i = self.buf.find(b'\n')
            while i >= 0:
                line = self.buf[:i]
                self.buf = self.buf[i+1:]
                k = line.find(prefix.encode())
                if k >= 0:
                    return line[k:].decode(errors='replace').strip()
                i = self.buf.find(b'\n')
            d = self.ser.read(4096)
            if d:
                self.buf += d
        return None

    def drain(self, secs=0.2):
        self.ser.timeout = secs
        end = time.time() + secs
        while time.time() < end:
            d = self.ser.read(4096)
            if not d:
                break

USB_ID_702 = 'ffff/ffff/200'

def _usb_product(tty_name):
    """(PRODUCT, iface) of the USB device behind a ttyACMx name.
    iface is the USB interface number from the tty's device path
    (e.g. '.../1-1:1.2' -> '2')."""
    q = os.path.realpath('/sys/class/tty/%s/device' % tty_name)
    b = os.path.basename(q)
    iface = b.split(':')[-1].split('.')[-1] if ':' in b else ''
    prod = ''
    for _ in range(8):
        uev = os.path.join(q, 'uevent')
        if os.path.exists(uev):
            info = dict(l.strip().split('=', 1) for l in open(uev) if '=' in l)
            prod = info.get('PRODUCT', '')
            if prod.count('/') == 2 and not prod.startswith('1d6b'):
                break
        nq = os.path.dirname(q)
        if nq == q:
            break
        q = nq
    return prod, iface

def find_702_ports():
    """BL702 dual-CDC by USB identity (PRODUCT ffff/ffff/200):
    CDC1 = USB interface 1.0 (console), CDC2 = interface 1.2 (bridge/OTA).
    Returns (cdc1_port, cdc2_port); either may be None."""
    cdc1 = cdc2 = None
    for p in sorted(glob.glob('/sys/class/tty/ttyACM*')):
        name = p.split('/')[-1]
        prod, iface = _usb_product(name)
        if prod != USB_ID_702:
            continue
        if iface == '0':
            cdc1 = '/dev/' + name
        elif iface == '2':
            cdc2 = '/dev/' + name
    return cdc1, cdc2

def resolve_702_ports(port_arg):
    """Auto-detected (cdc1, cdc2). An explicit port_arg is honored only if
    it really belongs to the dual-CDC device (role taken from its USB
    interface number); otherwise it is ignored with a note."""
    cdc1, cdc2 = find_702_ports()
    if port_arg:
        name = os.path.basename(port_arg)
        prod, iface = _usb_product(name)
        if prod == USB_ID_702:
            if iface == '2':
                cdc2 = '/dev/' + name
            elif iface == '0':
                cdc1 = '/dev/' + name
        else:
            print('note: %s is not the BL702 dual-CDC device (PRODUCT=%s); '
                  'using auto-detected ports' % (port_arg, prod or 'unknown'))
    return cdc1, cdc2

def restore_bridge_baud(con_port):
    """After 602 flashing (which uses 500k/1M), restore the bridge to 2M
    via the ACM0 console so 602 logs and shell work again."""
    con = serial.Serial(con_port, 2000000, timeout=0.1)
    con.timeout = 0.1
    end = time.time() + 0.3
    while time.time() < end:
        if not con.read(4096):
            break
    con.write(b'uart1_baud 2000000\n')
    time.sleep(0.5)
    end = time.time() + 0.5
    while time.time() < end:
        if not con.read(4096):
            break
    con.close()
    print('bridge baud restored to 2000000')

def warmup_sync(port, baud):
    """Send one sync to lock the 602 bootrom autobaud. Returns True if
    the bootrom replied OK."""
    for i in range(3):
        try:
            p = serial.Serial(port, baud, timeout=0.1)
        except Exception:
            time.sleep(0.5)
            continue
        end = time.time() + 0.3
        while time.time() < end:
            if not p.read(4096):
                break
        p.write(b'BOUFFALOLAB5555RESET\x00\x00')
        time.sleep(0.1)
        end = time.time() + 0.5
        r = b''
        while time.time() < end:
            d = p.read(4096)
            if d: r += d; end = time.time() + 0.2
        p.close()
        if b'\x4f\x4b' in r:
            print('  warmup sync: OK (bootrom locked)')
            return True
        time.sleep(0.3)
    return False

def flash_602(args, data_port, con_port):
    """602 upgrade: prog602_boot (via ACM0 console) -> bflb_iot_tool over
    the CDC2 passthrough -> prog602_flash."""
    import subprocess as sp

    def cdc2_cmd(cmd_text, prefix, timeout=2.5):
        # send a control line on ACM1 (the 702 firmware intercepts it) and
        # wait for the matching reply
        con = serial.Serial(data_port, 1000000, timeout=0.1)
        end = time.time() + 0.3
        while time.time() < end:
            if not con.read(4096):
                break
        con.write((cmd_text + '\n').encode())
        end = time.time() + timeout
        buf = b''
        got = None
        while time.time() < end:
            d = con.read(4096)
            if d:
                buf += d
                i = buf.find(prefix.encode())
                if i >= 0:
                    got = prefix
                    break
        con.close()
        return got

    tool_args = [
        DEVCUBE + '/bflb_iot_tool-ubuntu', '--chipname', 'bl602',
        '--interface', 'uart', '--port', data_port,
        '--baudrate', '1000000', '--xtal', '40M',
        '--dts', args.dts602, '--pt', args.pt602, '--boot2', args.boot2602,
        '--firmware', os.path.abspath(args.firmware),
    ]

    fw_size = os.path.getsize(args.firmware)
    print('602 upgrade: %s (%d B) via %s @500k' %
          (args.firmware, fw_size, data_port))

    for attempt in range(args.retries):
        cdc2_cmd('uart1_baud 1000000', 'UART1_BAUD_OK')
        cdc2_cmd('prog602_boot', '602_IN_BOOT')
        time.sleep(0.5)
        warmup_sync(data_port, 500000)
        out = ''

        try:
            r = sp.run(tool_args, capture_output=True, text=True, timeout=900)
            out = (r.stdout or '') + (r.stderr or '')
        except Exception as e:
            print('  tool exception: %s' % str(e)[:120])
        print('  [tool out=%d B]' % len(out))
        if attempt == 0:
            print(out[-600:])
        if 'All Success' in out:
            print('602 flash: All Success (attempt %d)' % (attempt + 1))
            cdc2_cmd('prog602_flash', '602_IN_FLASH')  # 602 boots new fw
            restore_bridge_baud(con_port)
            print('602 rebooted into new firmware')
            return True
        stages = sum(1 for l in out.splitlines() if 'programming' in l)
        tail = [l for l in out.splitlines()
                if any(k in l for k in ('ack', 'Error', 'FL0', 'DTR', 'Not'))]
        print('602 flash attempt %d failed (stages: %d): %s' %
              (attempt + 1, stages, ' | '.join(x.strip()[:60] for x in tail[-3:])))
    cdc2_cmd('prog602_flash', '602_IN_FLASH')
    restore_bridge_baud(con_port)
    print('602 flash failed after %d attempts' % args.retries)
    return False

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('port', nargs='?', default=None,
                    help='optional; dual-CDC ports auto-detected by USB id '
                         '(ffff/ffff/200) when omitted')
    ap.add_argument('firmware')
    ap.add_argument('baud', nargs='?', default='2000000')
    ap.add_argument('--chip', choices=['bl702', 'bl602'], default='bl702')
    ap.add_argument('--bootinfo', default=None, help='use existing bootinfo.bin, skip --build')
    ap.add_argument('--dts602', default=DEFAULT_DTS_602)
    ap.add_argument('--pt602', default=DEFAULT_PT_602)
    ap.add_argument('--boot2602', default=DEFAULT_BOOT2_602)
    ap.add_argument('--retries', type=int, default=8)
    ap.add_argument('--dts', default=DEFAULT_DTS)
    ap.add_argument('--pt', default=DEFAULT_PT)
    ap.add_argument('--boot2', default=DEFAULT_BOOT2)
    ap.add_argument('--chunk', type=int, default=B64_CHUNK)
    ap.add_argument('--compressed', dest='compressed', action='store_true',
                    default=True,
                    help='send the DevCube OTA container (FW_OTA.bin.xz.ota) '
                         'as-is (default); boot2 decompresses into the '
                         'partner slot on next boot')
    ap.add_argument('--raw', dest='compressed', action='store_false',
                    help='wrap and send the raw firmware bin instead '
                         '(image + SHA, no compression)')
    args = args_namespace = ap.parse_args()

    if args.chip == 'bl602':
        con_port, data_port = resolve_702_ports(args.port)
        if not (con_port and data_port):
            print('BL702 dual-CDC not found: need USB PRODUCT %s with '
                  'interfaces 1.0 (CDC1) and 1.2 (CDC2)' % USB_ID_702)
            sys.exit(1)
        print('702 CDC1 console %s | CDC2 bridge %s' % (con_port, data_port))
        ok = flash_602(args, data_port, con_port)
        sys.exit(0 if ok else 1)

    if args.compressed:
        if args.firmware.endswith('.xz.ota'):
            ota_path = args.firmware
        else:
            # Build output is enough as input. DevCube creates the compressed
            # OTA container in its standard bl702/ota output directory.
            build_bootinfo(args.firmware, args)
            ota_path = BL702_DIR + '/ota/FW_OTA.bin.xz.ota'
            if not os.path.exists(ota_path):
                print('compressed OTA artifact was not generated: %s' % ota_path)
                sys.exit(1)
        img = load_xz_ota_body(ota_path)
        print('compressed OTA body from %s: %d B (boot2 decompresses at boot)'
              % (ota_path, len(img)))
    else:
        img = load_image(args.firmware, args.bootinfo, args)
    # pad the image (before the sha) so the transfer's last chunk is also a
    # multiple of 3: base64 of every chunk then contains no '=' padding
    # (older device firmware rejects '='; the pad bytes are harmless)
    pad = (3 - (len(img) + 32) % 3) % 3   # keep (img+pad+sha) 3-aligned
    if pad:
        img += b'\x00' * pad
    sha = hashlib.sha256(img).digest()
    data = img + sha
    total = len(data)
    assert total % 3 == 0
    print('packaged %s: image %d B, total %d B (+32B SHA)' %
          (args.firmware, len(img), total))

    cdc1, ota_port = resolve_702_ports(args.port)
    if not ota_port:
        print('BL702 CDC2 (OTA/bridge) port not found: need USB PRODUCT %s '
              'interface 1.2' % USB_ID_702)
        sys.exit(1)
    print('OTA via CDC2 %s' % ota_port)
    ser = serial.Serial(ota_port, int(args.baud), timeout=0.1)
    con = Console(ser)
    con.drain(0.3)
    def ota_cmd(text, prefix, timeout):
        # send a command as its own burst; scan reply lines for the token
        # anywhere in the line (CLI prompt / bridge noise may precede it)
        con.drain(0.25)          # separate burst from any prior traffic
        con.cmd(text)
        end = time.time() + timeout
        tail = b''
        while time.time() < end:
            i = con.buf.find(b'\n')
            while i >= 0:
                line = con.buf[:i]
                con.buf = con.buf[i+1:]
                k = line.find(prefix.encode())
                if k >= 0:
                    return line[k:].decode(errors='replace').strip()
                tail = line
                i = con.buf.find(b'\n')
            d = ser.read(4096)
            if d:
                con.buf += d
        print('  timeout waiting for %s; last line: %s' %
              (prefix, tail.decode(errors='replace')[:120]))
        return None

    def arm():
        # NOTE: ACM1 is normally the 602 passthrough; a command written
        # right after other traffic can be merged into one USB burst and
        # forwarded to the 602. Send, verify, and retry with gaps.
        for i in range(5):
            line = ota_cmd('serial_ota', 'OTA_ARMED', 2.5)
            if line:
                return True
            time.sleep(0.7)
        return False

    # clear any leftover OTA session: abort may reach either the OTA
    # handler or (if in passthrough) the 602 - both are harmless
    ota_cmd('ota_abort', 'OTA_ABORTED', 2)
    time.sleep(0.5)

    line = None
    for i in range(3):
        if not arm():
            continue
        line = ota_cmd('serial_ota %d' % total, 'OTA_READY', 10)
        if line:
            break
        # a stale session can swallow the start line: abort and redo
        ota_cmd('ota_abort', 'OTA_ABORTED', 2)
        time.sleep(0.5)
    if not line:
        print('failed to start OTA session')
        sys.exit(1)
    parts = line.split()
    total_d, offset = int(parts[1]), int(parts[2])
    if total_d != total:
        print('device session is for %d bytes, requested %d' % (total_d, total))
        sys.exit(1)
    print('session ready, resuming at %d/%d' % (offset, total))
    con.drain(0.2)

    fi = 0
    nf = (total - offset + args.chunk - 1) // args.chunk
    off = offset
    while off < total:
        chunk = data[off:off+args.chunk]
        b64 = base64.b64encode(chunk).decode()
        for attempt in range(RETRIES):
            con.cmd('ota_data %s' % b64)
            line = con.wait_line('OTA_ACK', TIMEOUT)
            if line:
                new_off = int(line.split()[1])
                if new_off == off + len(chunk):
                    break
                # stale/duplicate ack, keep waiting for the right one
                line = None
            print('  chunk %d/%d attempt %d: %s' %
                  (fi+1, nf, attempt+1, line or 'TIMEOUT'))
        else:
            print('chunk %d failed after %d retries, aborting' % (fi+1, RETRIES))
            con.cmd('ota_abort')
            sys.exit(1)
        off += len(chunk)
        fi += 1
        if fi % 25 == 0 or off >= total:
            print('  %d/%d chunks, %d/%d bytes' % (fi, nf, off, total))

    print('transfer done, ota_end (verify + switch + reboot) ...')
    con.cmd('ota_end')
    try:
        end = time.time() + 30
        while time.time() < end:
            line = con.wait_line('OTA_', 2)
            if line is None:
                continue
            if line.startswith('OTA_DONE') or line.startswith('OTA_RECV_DONE'):
                print('device verified and rebooting into new firmware')
                return
            if line.startswith('OTA_FAIL'):
                print('OTA_FAIL (sha mismatch or ptable error)')
                sys.exit(1)
            if line.startswith('OTA_ERR'):
                print(line)
                sys.exit(1)
        print('no more output - device rebooted.')
    except serial.SerialException:
        # the device reboots on success and drops the USB port
        print('device rebooting into new firmware (port dropped)')
    print('note: hosal_ota_finish auto_reset reboots on success; if the new')
    print('image did not come up, boot2 falls back per partition age rules.')

if __name__ == '__main__':
    main()

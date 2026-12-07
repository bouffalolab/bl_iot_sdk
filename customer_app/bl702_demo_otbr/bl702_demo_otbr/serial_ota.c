/*
 * Copyright (c) 2016-2026 Bouffalolab.
 *
 * This file is part of
 *     *** Bouffalolab Software Dev Kit ***
 *      (see www.bouffalolab.com).
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *   1. Redistributions of source code must retain the above copyright notice,
 *      this list of conditions and the following disclaimer.
 *   2. Redistributions in binary form must reproduce the above copyright notice,
 *      this list of conditions and the following disclaimer in the documentation
 *      and/or other materials provided with the distribution.
 *   3. Neither the name of Bouffalo Lab nor the names of its contributors
 *      may be used to endorse or promote products derived from this software
 *      without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * SerialOTA v3 - 702 firmware upgrade on CDC2 (ACM1).
 *
 * ACM1 doubles as the 602 passthrough pipe and the 702 upgrade port.
 * Normal state: every byte is forwarded to/from the 602 UART.
 * A line consisting of exactly "serial_ota" arms the upgrade handler
 * (passthrough suspended, 10s window). Inside the window the host starts
 * the session and streams base64 chunks as text lines. "ota_abort" or
 * "ota_exit" returns ACM1 to passthrough.
 *
 *   serial_ota            (line, in NORMAL)  -> OTA_ARMED
 *   serial_ota <total>    (line, in ARMED)   -> OTA_READY <total> <offset>
 *   ota_data <base64>     (line, in OTA)     -> OTA_ACK <offset> / OTA_ERR ...
 *   ota_end               (line, in OTA)     -> OTA_DONE (reboots) / OTA_ERR ...
 *   ota_stat              (line, in OTA)     -> OTA_STAT <active> <total> <offset>
 *   ota_abort | ota_exit  (line, in OTA)     -> OTA_ABORTED
 */
#include "serial_ota.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <FreeRTOS.h>
#include <task.h>
#include <hosal_ota.h>
#include <bl702_usb_cdc.h>
#include <bl_gpio.h>
#include "usb_dual_cdc.h"

#define ARM_MAGIC       "serial_ota"
#define ARM_WINDOW_MS   10000
#define LINE_MAX        2048
#define B64_MAX         1900    /* "ota_data " + 1900 + NUL < LINE_MAX(2048) */
#define RAW_MAX         ((B64_MAX / 4) * 3)

typedef enum { M_NORMAL, M_ARMED, M_OTA } ota_mode_t;

static ota_mode_t s_mode = M_NORMAL;
static TickType_t s_deadline;
static char s_line[LINE_MAX];
static int s_len;
static struct {
    uint8_t active;
    uint32_t total;
    uint32_t offset;
} s_sess;

int serial_ota_in_progress(void)
{
    return s_mode != M_NORMAL;
}

static void cdc2_put(const char *s)
{
    int len = strlen(s), off = 0, n;

    while (off < len) {
        n = usb_cdc2_write((const uint8_t *)s + off, len - off);
        if (n <= 0) {
            vTaskDelay(1);
        } else {
            off += n;
        }
    }
}

static void back_to_normal(void)
{
    s_mode = M_NORMAL;
    s_len = 0;
}

static int b64_val(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static int b64_decode(const char *in, uint8_t *out, int out_max)
{
    int n = strlen(in);
    int acc = 0, bits = 0, o = 0, i;

    if (n == 0 || n % 4 != 0) {
        return -1;
    }
    while (n > 0 && in[n - 1] == '=') {
        n--; /* base64 padding */
    }
    for (i = 0; i < n; i++) {
        int v = b64_val(in[i]);
        if (v < 0) {
            return -1;
        }
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= out_max) {
                return -1;
            }
            out[o++] = (acc >> bits) & 0xFF;
        }
    }
    return o;
}

static void session_start(uint32_t total)
{
    int resumed = s_sess.active;

    if (resumed && s_sess.total != total) {
        hosal_ota_abort();
        resumed = 0;
    }
    if (!resumed) {
        if (hosal_ota_start(total)) {
            cdc2_put("OTA_ERR start\r\n");
            return;
        }
        s_sess.active = 1;
        s_sess.total = total;
        s_sess.offset = 0;
    }
    s_mode = M_OTA;
    {
        char rsp[64];
        snprintf(rsp, sizeof(rsp), "OTA_READY %lu %lu\r\n",
                 (unsigned long)s_sess.total, (unsigned long)s_sess.offset);
        cdc2_put(rsp);
    }
}

static void handle_line(char *line)
{
    if (s_mode == M_ARMED) {
        if (!strncmp(line, ARM_MAGIC, sizeof(ARM_MAGIC) - 1) &&
            (line[sizeof(ARM_MAGIC) - 1] == ' ' ||
             line[sizeof(ARM_MAGIC) - 1] == '\0')) {
            session_start((uint32_t)strtoul(line + sizeof(ARM_MAGIC) - 1,
                                            NULL, 10));
            if (s_mode != M_OTA) {
                back_to_normal();
            }
        } else {
            cdc2_put("OTA_ERR expect serial_ota <total>\r\n");
            back_to_normal();
        }
        return;
    }

    /* M_OTA */
    if (!strcmp(line, ARM_MAGIC)) {
        /* re-initiate mid-session: abort and re-arm */
        if (s_sess.active) {
            hosal_ota_abort();
            s_sess.active = 0;
            s_sess.total = 0;
            s_sess.offset = 0;
        }
        s_mode = M_ARMED;
        s_len = 0;
        s_deadline = xTaskGetTickCount() + pdMS_TO_TICKS(ARM_WINDOW_MS);
        cdc2_put("OTA_ARMED\r\n");
        return;
    }
    if (!strcmp(line, "ota_abort") || !strcmp(line, "ota_exit")) {
        if (s_sess.active) {
            hosal_ota_abort();
            s_sess.active = 0;
            s_sess.total = 0;
            s_sess.offset = 0;
        }
        cdc2_put("OTA_ABORTED\r\n");
        back_to_normal();
        return;
    }
    if (!strcmp(line, "ota_stat")) {
        char rsp[64];
        snprintf(rsp, sizeof(rsp), "OTA_STAT %u %lu %lu\r\n", s_sess.active,
                 (unsigned long)s_sess.total, (unsigned long)s_sess.offset);
        cdc2_put(rsp);
        return;
    }
    if (!strcmp(line, "ota_end")) {
        if (!s_sess.active) {
            cdc2_put("OTA_ERR no_session\r\n");
            return;
        }
        if (s_sess.offset != s_sess.total) {
            char rsp[80];
            snprintf(rsp, sizeof(rsp), "OTA_ERR incomplete %lu %lu\r\n",
                     (unsigned long)s_sess.offset,
                     (unsigned long)s_sess.total);
            cdc2_put(rsp);
            return;
        }
        /* The 702 reboot glitches the shared 3.3V rail and the BOOT/RESET
         * lines; a running 602 brownout-latches on it (observed twice).
         * Hold the 602 in reset across the reboot: */
#if PROG602_GPIO_EN
        bl_gpio_output_set(PROG602_RESET_PIN, 0);
#endif
        cdc2_put("OTA_RECV_DONE\r\n");
        if (hosal_ota_finish(1, 1)) {
            cdc2_put("OTA_FAIL\r\n");
#if PROG602_GPIO_EN
            bl_gpio_output_set(PROG602_RESET_PIN, 1);   /* release */
#endif
        }
        /* success: auto_reset reboots inside hosal_ota_finish; the fresh
         * firmware releases the 602 (prog602_gpio_init) so it boots clean */
        return;
    }
    if (!strncmp(line, "ota_data ", 9)) {
        static uint8_t raw[RAW_MAX];
        const char *b64 = line + 9;
        int n;

        if (strlen(b64) > B64_MAX) {
            cdc2_put("OTA_ERR too_long\r\n");
            return;
        }
        n = b64_decode(b64, raw, RAW_MAX);
        if (n <= 0) {
            cdc2_put("OTA_ERR decode\r\n");
            return;
        }
        if (s_sess.offset + (uint32_t)n > s_sess.total) {
            cdc2_put("OTA_ERR overflow\r\n");
            return;
        }
        if (hosal_ota_update(s_sess.total, s_sess.offset, raw, n)) {
            cdc2_put("OTA_ERR write\r\n");
            return;
        }
        s_sess.offset += n;
        {
            char rsp[48];
            snprintf(rsp, sizeof(rsp), "OTA_ACK %lu\r\n",
                     (unsigned long)s_sess.offset);
            cdc2_put(rsp);
        }
        return;
    }
    cdc2_put("OTA_ERR unknown\r\n");
}

int serial_ota_feed(const uint8_t *data, int len)
{
    int i = 0;

    if (s_mode == M_NORMAL) {
        if (len < (int)(sizeof(ARM_MAGIC) - 1) ||
            memcmp(data, ARM_MAGIC, sizeof(ARM_MAGIC) - 1)) {
            return 0;
        }
        /* arm; consume only the arming line itself, the host may have
         * pipelined the "serial_ota <total>" start line in the same burst */
        i = sizeof(ARM_MAGIC) - 1;
        while (i < len && (data[i] == '\r' || data[i] == '\n' || data[i] == ' ')) {
            i++;
        }
        s_mode = M_ARMED;
        s_len = 0;
        s_deadline = xTaskGetTickCount() + pdMS_TO_TICKS(ARM_WINDOW_MS);
        cdc2_put("OTA_ARMED\r\n");
        if (i >= len) {
            return 1;
        }
        /* fall through: process the remaining bytes in ARMED state */
    }

    if (s_mode == M_ARMED &&
        xTaskGetTickCount() > s_deadline) {
        cdc2_put("OTA_ERR arm_timeout\r\n");
        back_to_normal();
        return 1;
    }

    /* ARMED / OTA: accumulate a line */
    for (i = 0; i < len; i++) {
        uint8_t b = data[i];

        if (b == '\n') {
            s_line[s_len] = '\0';
            handle_line(s_line);
            s_len = 0;
            if (s_mode == M_NORMAL) {
                break;
            }
        } else if (b == '\r') {
            continue;
        } else if (s_len < LINE_MAX - 1) {
            s_line[s_len++] = b;
        } else {
            cdc2_put("OTA_ERR line_too_long\r\n");
            s_len = 0;
        }
    }
    return 1;
}

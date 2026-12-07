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
#include "usb_dual_cdc.h"
#include "serial_ota.h"

#include <FreeRTOS.h>
#include <task.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cli.h>

#include <bl_gpio.h>
#include <hal_gpio.h>
#include <hosal_uart.h>
#include <bl702_usb_cdc.h>
#include "app_console.h"

HOSAL_UART_DEV_DECL(uart602, USB_CDC2_UART_ID, USB_CDC2_UART_TX_PIN,
                    USB_CDC2_UART_RX_PIN, USB_CDC2_UART_BAUD);

static int cdc2_uart_init_ret;
static uint32_t cdc2_uart_baud = USB_CDC2_UART_BAUD;

static void uart602_reinit(void)
{
    uart602.config.baud_rate = cdc2_uart_baud;
    cdc2_uart_init_ret = hosal_uart_init(&uart602);
}

static void prog602_gpio_init(void)
{
#if PROG602_GPIO_EN
    bl_gpio_enable_output(PROG602_BOOT_PIN, 0, 0);
    bl_gpio_enable_output(PROG602_RESET_PIN, 0, 0);
    /* this board: IO8 high + reset = bootrom, low + reset = flash boot */
    bl_gpio_output_set(PROG602_BOOT_PIN, 0);
    bl_gpio_output_set(PROG602_RESET_PIN, 1);
#endif
}

int usb_cdc2_set_baud(uint32_t baudrate)
{
    if (baudrate < 1200 || baudrate > 3000000) {
        return -1;
    }
    return hosal_uart_ioctl(&uart602, HOSAL_UART_BAUD_SET, (void *)baudrate);
}

/* 602 -> host outbound ring: EP5 may be busy (host not polling IN at that
 * instant, e.g. while it is writing the sync). Without buffering, the
 * bootrom's short "OK" reply could be dropped entirely. */
static uint8_t out_ring[1024];
static int out_r, out_w;

/* push into the outbound ring, dropping newest bytes on overflow */
static void out_ring_push(const uint8_t *d, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        int next = (out_w + 1) % (int)sizeof(out_ring);
        if (next == out_r) {
            return;
        }
        out_ring[out_w] = d[i];
        out_w = next;
    }
}

static void prog602_reset_pulse(void);

static void usb_cdc2_bridge_task(void *arg)
{
    uint8_t buf[64];
    uint8_t out[64];
    int n;
    int i;
    int m;
    /* BL602 bootrom download mode leaves its TX pin floating: line noise is
     * framed by UART1 as a steady stream of 0xff bytes (~540 B/s) which
     * chokes the flash tool's pre-check. Drop runs of >=32 consecutive 0xff
     * on the 602 -> host direction. */
    static int rx_ff_run;
    /* Coalesce host->UART1 data: USB delivers the flash tool's probe/sync in
     * separate packets with millisecond gaps; the BL602 bootrom autobaud then
     * mis-locks on the fragmented stream. Buffer until the stream goes idle
     * (2 loop ticks) or the buffer is full, then emit one contiguous burst. */
    static uint8_t tx_buf[256];
    static int tx_len;
    static int tx_idle;

    (void)arg;
    while (1) {
        n = usb_cdc2_read(buf, sizeof(buf));
        if (n > 0) {
            /* 602 boot control lines on ACM1 (exact-line match at burst
             * start; the rest of the burst must be only CR/LF) */
            {
                static const char bl602_boot_l[] = "prog602_boot";
                static const char bl602_flash_l[] = "prog602_flash";
                static const char bl602_baud_l[] = "uart1_baud ";
                const char *match = NULL;
                int mlen = 0;

                if (n >= (int)sizeof(bl602_boot_l) - 1 &&
                    !memcmp(buf, bl602_boot_l, sizeof(bl602_boot_l) - 1)) {
                    match = bl602_boot_l;
                    mlen = sizeof(bl602_boot_l) - 1;
                } else if (n >= (int)sizeof(bl602_flash_l) - 1 &&
                           !memcmp(buf, bl602_flash_l,
                                   sizeof(bl602_flash_l) - 1)) {
                    match = bl602_flash_l;
                    mlen = sizeof(bl602_flash_l) - 1;
                } else if (n > (int)sizeof(bl602_baud_l) - 1 &&
                           !memcmp(buf, bl602_baud_l,
                                   sizeof(bl602_baud_l) - 1)) {
                    /* uart1_baud <baud> on ACM1: set the 602 bridge rate */
                    uint32_t b = (uint32_t)strtoul(
                        (const char *)buf + sizeof(bl602_baud_l) - 1,
                        NULL, 10);
                    if (b >= 1200 && b <= 3000000) {
                        cdc2_uart_baud = b;
                        usb_cdc2_set_baud(cdc2_uart_baud);
                        usb_cdc2_write((const uint8_t *)"UART1_BAUD_OK\r\n", 16);
                    } else {
                        usb_cdc2_write((const uint8_t *)"UART1_BAUD_ERR\r\n", 17);
                    }
                    continue;
                }
                if (match) {
                    int j = mlen;
                    while (j < n && (buf[j] == '\r' || buf[j] == '\n' ||
                                     buf[j] == ' ')) {
                        j++;
                    }
                    if (j >= n) {           /* whole burst is the command */
#if PROG602_GPIO_EN
                        bl_gpio_output_set(PROG602_BOOT_PIN,
                                           match == bl602_boot_l ? 1 : 0);
                        prog602_reset_pulse();
#endif
                        usb_cdc2_write((const uint8_t *)(
                            match == bl602_boot_l ? "602_IN_BOOT\r\n"
                                                  : "602_IN_FLASH\r\n"), 14);
                        continue;
                    }
                }
            }
            if (serial_ota_feed(buf, n)) {
                /* consumed by the 702 OTA handler; flush pending
                 * passthrough bytes so they still reach the 602 */
                if (tx_len > 0) {
                    hosal_uart_send(&uart602, tx_buf, tx_len);
                    tx_len = 0;
                }
                continue;
            }
            tx_idle = 0;
            /* flush first if this burst would overflow, never drop bytes */
            if (tx_len > 0 && tx_len + n > (int)sizeof(tx_buf)) {
                m = hosal_uart_send(&uart602, tx_buf, tx_len);
                tx_len = 0;
            }
            for (i = 0; i < n; i++) {
                tx_buf[tx_len++] = buf[i];
            }
            /* keep pace on continuous streams: flush at half buffer */
            if (tx_len >= (int)sizeof(tx_buf) / 2) {
                hosal_uart_send(&uart602, tx_buf, tx_len);
                tx_len = 0;
            }
            continue;
        }

        if (tx_len > 0 && ++tx_idle >= 2) {
            hosal_uart_send(&uart602, tx_buf, tx_len);
            tx_len = 0;
            tx_idle = 0;
            continue;
        }

        if (serial_ota_in_progress()) {
            continue;   /* drop 602 logs: keep the OTA reply stream clean */
        }

        n = hosal_uart_receive(&uart602, buf, sizeof(buf));
        if (n > 0) {
            m = 0;
            for (i = 0; i < n; i++) {
                if (buf[i] == 0xff) {
                    if (rx_ff_run < 32) {
                        out[m++] = buf[i];
                    }
                    rx_ff_run++;
                } else {
                    rx_ff_run = 0;
                    out[m++] = buf[i];
                }
            }
            out_ring_push(out, m);
            continue;
        }

        /* drain the outbound ring: EP5 accepts what it can, the ring
         * holds the rest until the host polls IN */
        while (out_r != out_w) {
            int chunk = (out_w > out_r) ? out_w - out_r
                                        : (int)sizeof(out_ring) - out_r;
            m = usb_cdc2_write(&out_ring[out_r], chunk);
            if (m <= 0) {
                break;
            }
            out_r = (out_r + m) % (int)sizeof(out_ring);
        }
    }
}

static void prog602_reset_pulse(void)
{
#if PROG602_GPIO_EN
    bl_gpio_output_set(PROG602_RESET_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    bl_gpio_output_set(PROG602_RESET_PIN, 1);
#endif
}

static void cmd_prog602_boot(char *buf, int len, int argc, char **argv)
{
    (void)buf;
    (void)len;
    (void)argc;
    (void)argv;
#if PROG602_GPIO_EN
    /* this board: IO8 high + reset = bootrom UART ISP */
    bl_gpio_output_set(PROG602_BOOT_PIN, 1);
    prog602_reset_pulse();
    printf("BL602 in UART ISP mode (IO8 high)\r\n");
#else
    printf("BL602 GPIO control is disabled\r\n");
#endif
}

static void cmd_prog602_flash(char *buf, int len, int argc, char **argv)
{
    (void)buf;
    (void)len;
    (void)argc;
    (void)argv;
#if PROG602_GPIO_EN
    /* this board: IO8 low + reset = boot from flash */
    bl_gpio_output_set(PROG602_BOOT_PIN, 0);
    prog602_reset_pulse();
    printf("BL602 reset, flash boot\r\n");
#else
    printf("BL602 GPIO control is disabled\r\n");
#endif
}

static void cmd_uart1_baud(char *buf, int len, int argc, char **argv)
{
    (void)buf;
    (void)len;
    if (argc < 2) {
        printf("usage: uart1_baud <baud>\r\n");
        return;
    }
    cdc2_uart_baud = (uint32_t)atoi(argv[1]);
    usb_cdc2_set_baud(cdc2_uart_baud);
}

const static struct cli_command cmds_user[] STATIC_CLI_CMD_ATTRIBUTE = {
    {"prog602_boot", "enter BL602 UART ISP mode", cmd_prog602_boot},
    {"prog602_flash", "reset BL602 and boot from flash", cmd_prog602_flash},
    {"uart1_baud", "uart1_baud <baud>", cmd_uart1_baud},
};

void usb_dual_cdc_init(void)
{
    prog602_gpio_init();
    uart602_reinit();
    if (xTaskCreate(usb_cdc2_bridge_task, "cdc2_bridge", 512, NULL, 10,
                    NULL) != pdPASS) {
    }
}

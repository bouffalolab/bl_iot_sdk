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

/**
 * usb_dual_cdc.h
 *
 * Application-side UART bridge for the dual CDC component.
 *
 * CDC port 0 (interface 0/1): console port, wired to vfs/CLI/log
 *   (drop-in replacement of the bl702_usb_cdc component API).
 * CDC port 1 (interface 2/3): raw transparent pipe between USB host and
 *   UART1 (TX=GPIO4, RX=GPIO3) for BL602 log forwarding / ISP download.
 */
#ifndef __USB_DUAL_CDC_H__
#define __USB_DUAL_CDC_H__

#include <stdint.h>

/* UART1 pins connected to BL602, keep in sync with
 * bl_factory_params_IoTKitA_32M_702_3rhub-reset-pin.dts (uart@4000A100) */
#define USB_CDC2_UART_ID     1
#define USB_CDC2_UART_TX_PIN 2
#define USB_CDC2_UART_RX_PIN 9
#define USB_CDC2_UART_BAUD   2000000

/* BL602 BOOT/RESET control pins, keep in sync with the gpio_reset node
 * of the factory params dts actually flashed to the board!
 * (bl_factory_params_IoTKitA_32M_702_3rhub-reset-pin.dts: pin=6 boot=1,
 *  bl_factory_params_IoTKitA_32M_evb.dts: pin=11 boot=1) */
#define PROG602_BOOT_PIN  1
#define PROG602_RESET_PIN 6

/* Release BL602 from reset and select normal flash boot at startup. */
#define PROG602_GPIO_EN 1

void usb_dual_cdc_init(void);
int usb_cdc2_set_baud(uint32_t baudrate);

#endif /* __USB_DUAL_CDC_H__ */

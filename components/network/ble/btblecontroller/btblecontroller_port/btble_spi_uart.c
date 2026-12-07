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
#include "btble_spi_uart.h"
#include "ring_buffer.h"
#include "nxspi_hci.h"
#include "ring_buffer.h"


Ring_Buffer_Type spiRB;
static uint8_t spiBuf[1024];

__attribute__((__weak__)) void btble_spi_uart_rx_event(void)
{

}

__attribute__((__weak__)) void btble_spi_uart_tx_event(void)
{

}

void btble_spi_uart_init(void)
{
    Ring_Buffer_Init(&spiRB, spiBuf, sizeof(spiBuf), NULL, NULL);
}

uint32_t btble_spi_uart_get_rx_count(void)
{
    uint32_t len = Ring_Buffer_Get_Length(&spiRB);
    return len;
}

void btble_spi_rx_copy(uint8_t *data, uint32_t len)
{
    int ret = Ring_Buffer_Write(&spiRB, data, len);
    #if 0
    printf("Ring_Buffer_Write ret=%d\n", ret);
    printf("Ring buffer status:%d", 
           Ring_Buffer_Get_Status(&spiRB));
    #endif
}


uint32_t btble_spi_uart_read(uint8_t *data, uint32_t len)
{
    uint32_t cnt;

    cnt = Ring_Buffer_Get_Length(&spiRB);

    if(cnt < len){
        len = cnt;
    }

    Ring_Buffer_Read(&spiRB, data, len);
    return len;
}

void btble_spi_uart_write(uint8_t *data, uint32_t len)
{
    spi_hci_write(data,len);
    btble_spi_uart_tx_event();
}

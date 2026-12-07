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
#ifndef BLECONTROLLER_PORT_OS_H
#define BLECONTROLLER_PORT_OS_H

#include <stdbool.h>
#include <stdint.h>

typedef void (*blecontroller_task_fn_t)(void *);
typedef void *blecontroller_queue_t;

void blecontroller_task_new(blecontroller_task_fn_t entry, const char *name,
                           uint32_t stack_bytes, uint8_t priority, uint32_t *handle);
void blecontroller_task_delete(uint32_t handle);
uint8_t blecontroller_task_get_priority(uint32_t handle);
void blecontroller_task_delay(uint32_t ms);
bool blecontroller_is_in_isr(void);

blecontroller_queue_t blecontroller_queue_new(uint32_t length, uint32_t item_size);
void blecontroller_queue_free(blecontroller_queue_t queue);
bool blecontroller_queue_send(blecontroller_queue_t queue, const void *msg, uint32_t timeout_ticks);
bool blecontroller_queue_recv(blecontroller_queue_t queue, void *msg, uint32_t timeout_ticks);
void blecontroller_queue_send_from_isr(blecontroller_queue_t queue, const void *msg);

void blecontroller_free(void *ptr);

#endif

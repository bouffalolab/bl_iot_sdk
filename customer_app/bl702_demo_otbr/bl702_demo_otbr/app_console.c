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
#define APP_CONSOLE_IMPLEMENTATION
#include "app_console.h"

#include <stdio.h>
#include <stddef.h>
#include <vfs.h>

static int app_console_fd = -1;

void app_console_set_fd(int fd)
{
    app_console_fd = fd;
}

int app_console_printf(const char *format, ...)
{
    char output[512];
    va_list args;
    int length;
    int offset = 0;

    va_start(args, format);
    if (app_console_fd < 0) {
        length = vprintf(format, args);
        va_end(args);
        return length;
    }
    length = vsnprintf(output, sizeof(output), format, args);
    va_end(args);
    if (length <= 0) {
        return length;
    }

    if ((size_t)length >= sizeof(output)) {
        length = sizeof(output) - 1;
    }
    while (offset < length) {
        int written = aos_write(app_console_fd, output + offset, length - offset);
        if (written <= 0) {
            break;
        }
        offset += written;
    }
    return offset;
}

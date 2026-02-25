/**
 * SPDX-License-Identifier: Apache-2.0 
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <drivers/sbi_uart.h>
#include <arch/sbi.h>

bool uart_init(fusionvisor_uart_t* uart)
{
    return true;
}
void uart_enable(fusionvisor_uart_t* uart) {}

void uart_puts(fusionvisor_uart_t* uart, char const* const str)
{
    char const* ptr = str;
    while (*ptr) sbi_console_putchar(*ptr++);
}

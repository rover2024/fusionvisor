/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#ifndef __SBI_UART_H__
#define __SBI_UART_H__

#include <fusionvisor.h>

typedef volatile uint8_t fusionvisor_uart_t;

bool uart_init(fusionvisor_uart_t* uart);
void uart_enable(fusionvisor_uart_t* uart);
void uart_puts(fusionvisor_uart_t* uart,const char *s);

#endif /* __SBI_UART_H__ */

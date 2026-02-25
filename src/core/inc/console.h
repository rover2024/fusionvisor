/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#ifndef __CONSOLE_H__
#define __CONSOLE_H__

#include <fusionvisor.h>

void console_init();
void console_write(char const* const str);

#endif /* __CONSOLE_H__ */

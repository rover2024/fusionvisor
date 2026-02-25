/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#ifndef __ARCH_PLATFORM_H__
#define __ARCH_PLATFORM_H__

#include <fusionvisor.h>

struct arch_platform {
    paddr_t plic_base;
};

#endif /* __ARCH_PLATFORM_H__ */

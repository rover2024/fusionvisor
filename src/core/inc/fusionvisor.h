/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#ifndef __FUSIONVISOR_H__
#define __FUSIONVISOR_H__

#include <arch/fusionvisor.h>

#ifndef __ASSEMBLER__

#include <types.h>
#include <printk.h>
#include <util.h>

#define INFO(args, ...) \
    printk("FUSIONVISOR INFO: " args "\n" __VA_OPT__(, ) __VA_ARGS__);

#define WARNING(args, ...) \
    printk("FUSIONVISOR WARNING: " args "\n" __VA_OPT__(, ) __VA_ARGS__);

#define ERROR(args, ...)                                            \
    {                                                               \
        printk("FUSIONVISOR ERROR: " args "\n" __VA_OPT__(, ) __VA_ARGS__); \
        while (1)                                                   \
            ;                                                       \
    }

#endif /* __ASSEMBLER__ */

#endif /* __FUSIONVISOR_H__ */

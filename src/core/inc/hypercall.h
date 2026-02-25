/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#ifndef HYPERCALL_H
#define HYPERCALL_H

#include <fusionvisor.h>
#include <arch/hypercall.h>

enum {
    HC_INVAL = 0,
    HC_MEMORY_HOTPLUG = 2,
    HC_MEMORY_HOTPLUG_GUEST_FAIL = 3
};

enum {
    HC_E_SUCCESS = 0,
    HC_E_FAILURE = 1,
    HC_E_INVAL_ID = 2,
    HC_E_INVAL_ARGS = 3
};

typedef unsigned long (*hypercall_handler)( unsigned long arg0, 
                                            unsigned long arg1, 
                                            unsigned long arg2);

long int hypercall(unsigned long id);

#endif /* HYPERCALL_H */

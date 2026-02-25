/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#ifndef __VMM_H__
#define __VMM_H__

#include <fusionvisor.h>
#include <arch/vmm.h>
#include <vm.h>
#include <mem_prot/vmm.h>

struct vm* get_vm_by_id(int vm_id);
void vmm_init(unsigned long boot_start_time,unsigned long mem_init_finish_time);
void vmm_arch_init();

void vmm_io_init();

struct vm_install_info vmm_get_vm_install_info(struct vm_allocation *vm_alloc);
void vmm_vm_install(struct vm_install_info *install_info);

#endif /* __VMM_H__ */

/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <hypercall.h>
#include <cpu.h>
#include <vm.h>
#include <memory_hotplug.h>
#include <arch/sbi.h>
#include <arch/fences.h>
#include <arch/tlb.h>
#include <arch/csrs.h>
spinlock_t lock = SPINLOCK_INITVAL;
unsigned long mem_start_time;
unsigned long mem_end_time;
long int hypercall(unsigned long id) {
    long int ret = -HC_E_INVAL_ID;
    unsigned long arg0;
    unsigned long arg1;
    unsigned long arg2;

    switch(id){
        case HC_MEMORY_HOTPLUG:
            mem_start_time = CSRR(CSR_TIME);
            arg0 = vcpu_readreg(cpu()->vcpu, HYPCALL_ARG_REG(0));
            ret = memory_hotplug_hypercall(arg0);
            fence_sync();
            asm volatile("sfence.vma" : : : "memory");
            tlb_hyp_inv_all();
            tlb_vm_inv_all(cpu()->vcpu->vm->id);
            mem_end_time = CSRR(CSR_TIME);
            break;
        case HC_MEMORY_HOTPLUG_GUEST_FAIL:
            arg0 = vcpu_readreg(cpu()->vcpu, HYPCALL_ARG_REG(0));
            arg1 = vcpu_readreg(cpu()->vcpu, HYPCALL_ARG_REG(1));
            ret = memory_hotplug_guest_fail_hypercall(arg0, arg1);
            break;
        case 4:
            arg0 = vcpu_readreg(cpu()->vcpu, HYPCALL_ARG_REG(0));
            printk("mem_hotplug_statrt_time = %lu, mem_hotplug_end_time = %lu, total_time = %lu,,,,,,mem_start_time = %lu, mem_end_time = %lu, total_time = %lu\n",mem_hotplug_statrt_time, arg0, arg0 - mem_hotplug_statrt_time, mem_start_time, mem_end_time, mem_end_time- mem_start_time);
            ret = 0;
            break;
        default:
            WARNING("Unknown hypercall id %d", id);
    }

    return ret;
}

/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <fusionvisor.h>

#include <cpu.h>
#include <mem.h>
#include <interrupts.h>
#include <console.h>
#include <printk.h>
#include <platform.h>
#include <vmm.h>
#include <scheduler.h>
#include <arch/csrs.h>
extern unsigned long boot_start_time;
unsigned long mem_init_finish_time;

void init(cpuid_t cpu_id, paddr_t load_addr, unsigned long boot_start_time)
{
    /**
     * These initializations must be executed first and in fixed order.
     */

    cpu_init(cpu_id, load_addr);
    mem_init(load_addr);
    mem_init_finish_time = CSRR(CSR_TIME);
    /* -------------------------------------------------------------- */

    console_init();

    if (cpu()->id == CPU_MASTER) {
        printk("FusionVisor, CPU_MASTER = %d\n\r", CPU_MASTER);
    }

    interrupts_init();

    if(cpu()->id ==CPU_MASTER) {
        schedulers_init();
    }

    cpu_sync_barrier(&cpu_glb_sync);
    scheduler_alloc();
    // if(cpu()->id != CPU_MASTER) {
    //     while (true){}
    // }
    vmm_init(boot_start_time, mem_init_finish_time);
    /* Should never reach here */
    while (1);
}

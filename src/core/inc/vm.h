/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#ifndef __VM_H__
#define __VM_H__

#include <fusionvisor.h>
#include <arch/vm.h>

#include <mem.h>
#include <cpu.h>
#include <spinlock.h>
#include <emul.h>
#include <interrupts.h>
#include <bitmap.h>
#include <io.h>
#include <dynamic_rr.h>
#include <virtio_gpio.h>

enum {ALLOCATED, REMAINING};
struct vm_mem_region {
    paddr_t base;
    size_t size;
    colormap_t colors;
    bool place_phys;
    paddr_t phys;
    bool is_dynamic;
    int status;
    struct emul_mem dynamic_mem_emul;
};

struct vm_dev_region {
    paddr_t pa;
    vaddr_t va;
    size_t size;
    size_t interrupt_num;
    irqid_t *interrupts;
    streamid_t id; /* bus master id for iommu effects */
};
    
struct vm_platform {

    //this means vcpu_num && max static pcpu num
    size_t cpu_num;
    //init_cpu_num only for static vm
    size_t init_cpu_num;
    bool is_cpu_static;
    size_t region_num;
    struct vm_mem_region *regions;

    size_t ipc_num;
    struct ipc *ipcs;

    size_t dev_num;
    struct vm_dev_region *devs;

    size_t virtio_num;
    struct virtio_mmio_region *virtios;

    // /**
    //  * In MPU-based platforms which might also support virtual memory 
    //  * (i.e. aarch64 cortex-r) the hypervisor sets up the VM using an MPU by
    //  * default. If the user wants this VM to use the MMU they must set the
    //  * config mmu parameter to true;
    //  */
    bool mmu;

    struct arch_vm_platform arch;
};
struct vcpu_msg {
    uint32_t handler;
    uint32_t event;
    uint64_t data;
};

struct vcpuif {
    struct list event_list;

} __attribute__((aligned(PAGE_SIZE)));

struct vm {
    node_t node;

    vmid_t id;

    // 滑动窗口相关变量
    int *window_results;          // 窗口结果数组 (0:正常, 1:upset, 2:good)
    int window_index;             // 当前写入位置
    int total_upset_count;        // 窗口内总upset计数
    bool window_filled;           // 窗口是否已填满
    uint64_t cycle;
    uint64_t instret;
    int ipc_count;

    int reallocate_status;

    unsigned long mem_size;

    unsigned long mem_allocated_size;

    struct dynamic_rr rr;

    const struct vm_config* config;

    size_t abort_cpu_num;

    spinlock_t lock;
    struct cpu_synctoken sync;
    cpuid_t master;

    struct vcpu *vcpus;
    //vcpu num
    size_t cpu_num;
    //real allocated cpu num(only for static vm)
    size_t pcpu_num;
    cpumap_t cpus;

    struct addr_space as;

    struct vm_arch arch;

    struct list emul_mem_list;
    struct list emul_reg_list;

    struct vm_io io;

    BITMAP_ALLOC(interrupt_bitmap, MAX_INTERRUPTS);

    size_t ipc_num;
    struct ipc *ipcs;
    struct vcpuif *vcpuifs;
    int *vcpu_to_pcpu;


    //for virio
    struct virtio_gpio virtio_gpio;
    //struct Ppages* virtio_serial_pages;
    //struct Ppages* virtio_gpio_pages;
    bool virtio_gpio_flag;
    struct ppages virtio_gpio_ppage;
};
static inline struct vcpuif* vcpu_if(struct vm *vm, vcpuid_t vcpu_id)
{
    return &vm->vcpuifs[vcpu_id];
}

struct vcpu {
    node_t node;

    struct arch_regs regs;
    struct vcpu_arch arch;
    vcpuid_t id;
    cpuid_t phys_id;
    volatile bool active;
    spinlock_t active_lock;

    struct vm* vm;

    volatile int int_count;
};
void vcpu_send_msg(struct vm* vm, vcpuid_t vcpu_id, struct vcpu_msg* msg);
bool vcpu_get_msg(struct vcpu_msg* msg);
void vcpu_msg_handler();

struct vm_allocation {
    vaddr_t base;
    size_t size;
    struct vm *vm;
    struct vcpu *vcpus;
    struct vcpuif *vcpuifs;
    int *vcpu_to_pcpu;
};

extern struct vm vm;

struct vm* vm_init(struct vm_allocation* vm_alloc, const struct vm_config* config,
    bool master, vmid_t vm_id);
struct vm* vm_init2(struct vm_allocation* vm_alloc, const struct vm_config* config, vmid_t vm_id);
void vcpu_restore_csr(struct vcpu* vcpu);
void vcpu_store_csr(struct vcpu* vcpu);
struct vm* vm_init_before_run(struct vm* vm, const struct vm_config* config);
void vm_start(struct vm* vm, vaddr_t entry);
void vm_emul_add_mem(struct vm* vm, struct emul_mem* emu);
void vm_emul_add_reg(struct vm* vm, struct emul_reg* emu);
void vm_emul_remove_mem(struct vm* vm, vaddr_t addr);
emul_handler_t vm_emul_get_mem(struct vm* vm, vaddr_t addr);
emul_handler_t vm_emul_get_reg(struct vm* vm, vaddr_t addr);
void vcpu_init(struct vcpu* vcpu, struct vm* vm, vaddr_t entry);
void vm_msg_broadcast(struct vm* vm, struct cpu_msg* msg);
cpumap_t vm_translate_to_pcpu_mask(struct vm* vm, cpumap_t mask, size_t len);
cpumap_t vm_translate_to_vcpu_mask(struct vm* vm, cpumap_t mask, size_t len);
bool vm_dynamic_mem_emul_handler(struct emul_access *acc);
static inline struct vcpu* vm_get_vcpu(struct vm* vm, vcpuid_t vcpuid) {
    if (vcpuid < vm->cpu_num) {
        return &vm->vcpus[vcpuid];
    }
    return NULL;
}

static inline cpuid_t vm_translate_to_pcpuid(struct vm* vm, vcpuid_t vcpuid)
{
    //ssize_t i = bitmap_find_nth((bitmap_t*)&vm->cpus, sizeof(vm->cpus) * 8,vcpuid + 1, 0, true);
    cpuid_t i = vm->vcpus[vcpuid].phys_id;
    if(i < 0) {
        return INVALID_CPUID;
    } else {
        return (cpuid_t)i;
    }
}

static inline vcpuid_t vm_translate_to_vcpuid(struct vm* vm, cpuid_t pcpuid)
{
    if (vm->cpus & (1UL << pcpuid)) {
        return (cpuid_t)bitmap_count((bitmap_t*)&vm->cpus, 0, pcpuid, true);
    } else {
        return INVALID_CPUID;
    }
}

static inline bool vm_has_interrupt(struct vm* vm, irqid_t int_id)
{
    return !!bitmap_get(vm->interrupt_bitmap, int_id);
}

static inline void vcpu_inject_hw_irq(struct vcpu *vcpu, irqid_t id)
{
    vcpu_arch_inject_hw_irq(vcpu, id);
}

static inline void vcpu_inject_irq(struct vcpu *vcpu, irqid_t id)
{
    vcpu_arch_inject_irq(vcpu, id);
}

/* ------------------------------------------------------------*/

void vm_mem_prot_init(struct vm* vm, const struct vm_config* config);

/* ------------------------------------------------------------*/

void vm_arch_init(struct vm* vm, const struct vm_config* config);
void vcpu_arch_init(struct vcpu* vcpu, struct vm* vm);
void vcpu_run(struct vcpu* vcpu);
unsigned long vcpu_readreg(struct vcpu* vcpu, unsigned long reg);
void vcpu_writereg(struct vcpu* vcpu, unsigned long reg, unsigned long val);
unsigned long vcpu_readpc(struct vcpu* vcpu);
void vcpu_writepc(struct vcpu* vcpu, unsigned long pc);
void vcpu_arch_run(struct vcpu* vcpu);
void vcpu_arch_reset(struct vcpu* vcpu, vaddr_t entry);

extern unsigned long vm_mem_init_start_time;
extern unsigned long vm_mem_init_end_time;

#endif /* __VM_H__ */

/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <vm.h>
#include <string.h>
#include <mem.h>
#include <cache.h>
#include <config.h>
#include <objpool.h>
#include <fences.h>
#include <arch/csrs.h>
#include <virtio_gpio.h>

struct vcpu_msg_node {
    node_t node;
    struct vcpu_msg msg;
};

#define VCPU_MSG_POOL_SIZE_DEFAULT (128)
#ifndef VCPU_MSG_POOL_SIZE
#define VCPU_MSG_POOL_SIZE VCPU_MSG_POOL_SIZE_DEFAULT
#endif


unsigned long vm_mem_init_start_time;
unsigned long vm_mem_init_end_time;

OBJPOOL_ALLOC(vmsg_pool, struct vcpu_msg_node, VCPU_MSG_POOL_SIZE);

#define RR_BASE_TIME 1000000

void vm_emul_add_mem(struct vm* vm, struct emul_mem* emu)
{
    list_push(&vm->emul_mem_list, &emu->node);
}
void vm_emul_add_reg(struct vm* vm, struct emul_reg* emu)
{
    list_push(&vm->emul_reg_list, &emu->node);
}  
void vm_emul_remove_mem(struct vm* vm, vaddr_t addr)
{
    list_foreach(vm->emul_mem_list, struct emul_mem, emu) {
        if (addr >= emu->va_base && (addr < (emu->va_base + emu->size))) {
            list_rm(&vm->emul_mem_list, &emu->node);
            break;
        }
    }
}  
emul_handler_t vm_emul_get_mem(struct vm* vm, vaddr_t addr)
{
    emul_handler_t handler = NULL;
    list_foreach(vm->emul_mem_list, struct emul_mem, emu) {
        if (addr >= emu->va_base && (addr < (emu->va_base + emu->size))) {
            handler = emu->handler;
            break;
        }
    }

    return handler;
}

emul_handler_t vm_emul_get_reg(struct vm* vm, vaddr_t addr)
{
    emul_handler_t handler = NULL;
    list_foreach(vm->emul_reg_list, struct emul_reg, emu) {
        if(emu->addr == addr) {
            handler = emu->handler;
            break; 
        }
    }

    return handler;
}
static void vm_master_init(struct vm* vm, const struct vm_config* config, vmid_t vm_id)
{
    vm->master = cpu()->id;
    vm->config = config;
    vm->cpu_num = config->platform.cpu_num;
    vm->id = vm_id;
    if(!config->platform.is_cpu_static) {
        CSRW(sstatus, SSTATUS_FS_DIRTY);
        vm->rr.hist_index = 0;
        vm->rr.current_ts_ms = BASE_TS_MS;
        for (int j = 0; j < IPC_HISTORY_SIZE; ++j) {
            vm->rr.ipc_history[j] = 1.0f;  // 初始IPC=1.0
        }
    }

    //cpu_sync_init(&vm->sync, vm->cpu_num);

    vm_mem_prot_init(vm, config);
}

void vm_cpu_init(struct vm* vm)
{
    spin_lock(&vm->lock);
    vm->cpus |= (1UL << cpu()->id);
    spin_unlock(&vm->lock);
}

static vcpuid_t vm_calc_vcpu_id(struct vm* vm) {
    vcpuid_t vcpu_id = 0;
    for(size_t i = 0; i < cpu()->id; i++) {
        if (!!bit_get(vm->cpus, i)) vcpu_id++;
    }
    return vcpu_id;
}

void vm_vcpu_init(struct vm* vm, const struct vm_config* config)
{
    vcpuid_t vcpu_id = vm_calc_vcpu_id(vm);
    struct vcpu* vcpu = vm_get_vcpu(vm, vcpu_id);

    vcpu->id = vcpu_id;
    vcpu->phys_id = cpu()->id;
    vcpu->vm = vm;
    cpu()->vcpu = vcpu;

    vcpu_arch_init(vcpu, vm);
    vcpu_arch_reset(vcpu, config->entry);
}
bool vm_dynamic_mem_emul_handler(struct emul_access *acc)
{
    //printk("dynamic allocate memory addr = %lx\n", acc->addr);
    // only allow aligned word accesses
    //if (acc->width != 4 || acc->addr & 0x3) return false;
    struct ppages *pa_ptr = NULL;
    vaddr_t base = ALIGN_FLOOR(acc->addr, PAGE_SIZE);
    struct vm* vm = cpu()->vcpu->vm;
    vaddr_t va = mem_alloc_map(&vm->as, SEC_VM_ANY, pa_ptr,
        base, 1, PTE_VM_FLAGS);
    if (va != base) {
        ERROR("failed to allocate vm's dynamic region at 0x%lx", base);
    }
    vm->mem_allocated_size += PAGE_SIZE;
    // double mem_allocated_rate = (double)vm->mem_allocated_size / (double)vm->mem_size;
    // //printk("vm->mem_allocated_size = %ld, vm->mem_size = %ld\n", vm->mem_allocated_size, vm->mem_size);
    // if(mem_allocated_rate > 0.8) {
    //     for(int i = 0; i < vm->config->platform.region_num; i++) {
    //         struct vm_mem_region* reg = &vm->config->platform.regions[i];
    //         if(reg->status == REMAINING) {
    //             //printk(">>>vm_dynamic_mem_emul_handler  ready to inject irq\n");
    //             vcpu_inject_hw_irq(cpu()->vcpu, 47);
    //             break;
    //         }
    //     }
    // }
    return true;
}
void vm_map_mem_region(struct vm* vm, struct vm_mem_region* reg)
{

    if(reg->is_dynamic) {
        //printk("reg is dynamic, add_mem, reg->base = %lx, reg->size = %lx\n", reg->base, reg->size);
        reg->dynamic_mem_emul = (struct emul_mem) {
            .va_base = reg->base,
            .size = reg->size,
            .handler = vm_dynamic_mem_emul_handler
        };
        vm_emul_add_mem(vm, &reg->dynamic_mem_emul);
        return;
    }
    //printk("reg is static, alloc mem\n");
    size_t n = NUM_PAGES(reg->size);

    struct ppages pa_reg;
    struct ppages *pa_ptr = NULL;
    if (reg->place_phys) {
        pa_reg = mem_ppages_get(reg->phys, n);
        pa_reg.colors = reg->colors;        
        pa_ptr = &pa_reg;
    } else {
        pa_ptr = NULL;
    }
    //printk("reg 1\n");
    vaddr_t va = mem_alloc_map(&vm->as, SEC_VM_ANY, pa_ptr,
                (vaddr_t)reg->base, n, PTE_VM_FLAGS);
    //printk("reg 2\n");
    if (va != (vaddr_t)reg->base) {
        ERROR("failed to allocate vm's region at 0x%lx", reg->base);
    }
}

static void vm_map_img_rgn_inplace(struct vm* vm, const struct vm_config* config,
                                   struct vm_mem_region* reg)
{
    //printk("vm_map_img_rgn_inplace\n");
    vaddr_t img_base = config->image.base_addr;
    size_t img_size = config->image.size;
    /* mem region pages before the img */
    size_t n_before = NUM_PAGES(img_base - reg->base);
    /* pages after the img */
    size_t n_aft = NUM_PAGES((reg->base + reg->size) - (img_base + img_size));
    /* mem region pages for img */
    size_t n_img = NUM_PAGES(img_size);

    /* map img in place */
    struct ppages pa_img = mem_ppages_get(config->image.load_addr, n_img);

    mem_alloc_map(&vm->as, SEC_VM_ANY, NULL, (vaddr_t)reg->base, n_before,
        PTE_VM_FLAGS);
    if (all_clrs(vm->as.colors)) {
        /* map img in place */
        mem_alloc_map(&vm->as, SEC_VM_ANY, &pa_img, img_base, n_img,
            PTE_VM_FLAGS);
        /* we are mapping in place, config is already reserved */
    } else {
        /* recolour img */
        mem_map_reclr(&vm->as, img_base, &pa_img, n_img, PTE_VM_FLAGS);
    }
    /* map pages after img */
    mem_alloc_map(&vm->as, SEC_VM_ANY, NULL, img_base + NUM_PAGES(img_size)*PAGE_SIZE, n_aft,
        PTE_VM_FLAGS);
}

static void vm_install_image(struct vm* vm, struct vm_mem_region* reg) {
    //printk("vm_install_image\n");
    if (reg->place_phys) {
        paddr_t img_base = (paddr_t)vm->config->image.base_addr;
        paddr_t img_load_pa = vm->config->image.load_addr;
        size_t img_sz = vm->config->image.size;

        if (img_base == img_load_pa) {
            // The image is already correctly installed. Our work is done. 
            return;
        }

        if (range_overlap_range(img_base, img_sz, img_load_pa, img_sz)) {
            // We impose an image load region cannot overlap its runtime region.
            // This both simplifies the copying procedure as well as avoids
            // limitations of mpu-based memory management which does not allow
            // overlapping mappings on the same address space.
            ERROR("failed installing vm image. Image load region overlaps with"
                " image runtime region");
        }
    } 
    
    size_t img_num_pages = NUM_PAGES(vm->config->image.size);
    struct ppages img_ppages =
        mem_ppages_get(vm->config->image.load_addr, img_num_pages);
    vaddr_t src_va = mem_alloc_map(&cpu()->as, SEC_HYP_GLOBAL, &img_ppages,
        INVALID_VA, img_num_pages, PTE_HYP_FLAGS);
    vaddr_t dst_va = mem_map_cpy(&vm->as, &cpu()->as, vm->config->image.base_addr,
                                INVALID_VA, img_num_pages);
    memcpy((void*)dst_va, (void*)src_va, vm->config->image.size);
    cache_flush_range((vaddr_t)dst_va, vm->config->image.size);
    mem_unmap(&cpu()->as, src_va, img_num_pages, false);
    mem_unmap(&cpu()->as, dst_va, img_num_pages, false);
}

static void vm_map_img_rgn(struct vm* vm, const struct vm_config* config,
                           struct vm_mem_region* reg)
{
    if(!reg->place_phys && config->image.inplace) {
        printk("vm_map_img_rgn111\n");
        vm_map_img_rgn_inplace(vm, config, reg);
    } else {
        printk("vm_map_img_rgn222\n");
        unsigned long t1 = CSRR(CSR_TIME);
        vm_map_mem_region(vm, reg);
        unsigned long t2 = CSRR(CSR_TIME);
        vm_install_image(vm, reg);
        unsigned long t3 = CSRR(CSR_TIME);
        printk("t3 - t2 = %lu, t2- t1 = %lu\n", t3 - t2, t2 - t1);
    }
}

static void vm_init_mem_regions(struct vm* vm, const struct vm_config* config)
{
    //printk("vm_init_mem_regions\n");
    for (size_t i = 0; i < config->platform.region_num; i++) {
        struct vm_mem_region* reg = &config->platform.regions[i];
        if(reg->status == ALLOCATED) {
            vm->mem_size += reg->size;
            if(!reg->is_dynamic) {
                vm->mem_allocated_size += reg->size;
            }
            bool img_is_in_rgn = range_in_range(
                config->image.base_addr, config->image.size, reg->base, reg->size);
            if (img_is_in_rgn) {
                printk("region num = %d, in_rgn\n", i);
                vm_map_img_rgn(vm, config, reg);
            } else {
                printk("region num = %d, not_in_rgn\n", i);
                vm_map_mem_region(vm, reg);
            }
        }
    }
}

static void vm_init_dev(struct vm* vm, const struct vm_config* config)
{
    for (size_t i = 0; i < config->platform.dev_num; i++) {
        struct vm_dev_region* dev = &config->platform.devs[i];

        size_t n = ALIGN(dev->size, PAGE_SIZE) / PAGE_SIZE;

        if (dev->va != INVALID_VA) {
            mem_alloc_map_dev(&vm->as, SEC_VM_ANY, (vaddr_t)dev->va, dev->pa, n);
        }

        for (size_t j = 0; j < dev->interrupt_num; j++) {
            interrupts_vm_assign(vm, dev->interrupts[j]);
        }
    }

    if (io_vm_init(vm, config)) {
        for (size_t i = 0; i < config->platform.dev_num; i++) {
            struct vm_dev_region* dev = &config->platform.devs[i];
            if (dev->id) {
                if(!io_vm_add_device(vm, dev->id)){
                    ERROR("Failed to add device to iommu");
                }
            }
        }
    }
      
}

static void vm_virtio_init(struct vm* vm, const struct vm_config* config) {
    for(size_t i = 0; i < config->platform.virtio_num; i++) {
        struct virtio_mmio_region* virtio_mmio = &config->platform.virtios[i];
        if(virtio_mmio->device_id == VIRTIO_ID_GPIO) {
            printk("ready to VirtioGpioInit%lu\n\r", cpu()->id);
            virtio_gpio_init(vm, virtio_mmio);
            //seem to not nesccessary
            interrupts_vm_assign(vm, virtio_mmio->interrupt_id);
            printk("finish to VirtioGpioInit%lu\n\r", cpu()->id);
        }
    }
}

static void vm_init_windows(struct vm* vm, const struct vm_config* config) {
    if(config->platform.is_cpu_static) {
        int *tmp = NULL;
        int size = ALIGN(config->window_size * 4, PAGE_SIZE);
        if(size <= 0) {
            ERROR("windows_size not config\n");
        }
        tmp = mem_alloc_page(NUM_PAGES(size), SEC_HYP_GLOBAL, false);
        if(tmp == NULL) {
            ERROR("alloc vm->window_results fail\n");
        }
        vm->window_results = tmp;
        for(int i = 0; i < config->window_size; i++) {
            vm->window_results[i] = 0;
        }
    }
}

void vcpu_send_msg(struct vm* vm, vcpuid_t trgtvcpu, struct vcpu_msg *msg)
{
    struct vcpu_msg_node *node = objpool_alloc(&vmsg_pool);
    if (node == NULL) ERROR("cpu_id = %d, vcpu cant allocate msg node", cpu()->id);
    node->msg = *msg;
    list_push(&vcpu_if(vm, trgtvcpu)->event_list, (node_t *)node);
    fence_sync_write();
    //interrupts_cpu_sendipi(trgtcpu, IPI_CPU_MSG);
}

bool vcpu_get_msg(struct vcpu_msg *msg)
{
    struct vcpu_msg_node *node = NULL;
    struct vcpu* vcpu = cpu()->vcpu;
    if ((node = (struct vcpu_msg_node *)list_pop(&vcpu->vm->vcpuifs[vcpu->id].event_list)) !=
        NULL) {
        *msg = node->msg;
        objpool_free(&vmsg_pool, node);
        return true;
    }
    return false;
}

void vcpu_msg_handler()
{
    struct vcpu_msg msg;
    while (vcpu_get_msg(&msg)) {
        // if (msg.handler < ipi_cpumsg_handler_num &&
        //     ipi_cpumsg_handlers[msg.handler]) {
        //     ipi_cpumsg_handlers[msg.handler](msg.event, msg.data);
        // }
        if(msg.handler == 1) {
            switch (msg.event) {
                case 0:
                    printk("vcpu_msg_handler******************************\n\r");
                    CSRS(CSR_HVIP, HIP_VSSIP);
                    break;
                case 1: {
                    printk("vcpu_msg_handler HART_START\n\r");
                    //spin_lock(&cpu()->vcpu->arch.sbi_ctx.lock);
                    if(cpu()->vcpu->arch.sbi_ctx.state == START_PENDING) {
                        // struct vm* vm = vcpu->vm;
                        // paddr_t root_pt_pa;
                        // mem_translate(&cpu()->as, (vaddr_t)vm->as.pt.root, &root_pt_pa);
                        
                        // unsigned long hgatp = (root_pt_pa >> PAGE_SHIFT) | (HGATP_MODE_DFLT) |
                        //             ((vm->id << HGATP_VMID_OFF) & HGATP_VMID_MSK);
                        // CSRW(CSR_HGATP, hgatp);
                        struct vcpu* vcpu = cpu()->vcpu;
                        vcpu_arch_reset(cpu()->vcpu, cpu()->vcpu->arch.sbi_ctx.start_addr);
                        CSRW(sscratch, &vcpu->regs);
                        CSRW(CSR_HCOUNTEREN, HCOUNTEREN_TM);
                        CSRW(CSR_HTIMEDELTA, 0);
                        // CSRW(CSR_VSSTATUS, SSTATUS_SD | SSTATUS_FS_DIRTY | SSTATUS_XS_DIRTY);
                        CSRW(CSR_HIE, 0);
                        // CSRW(CSR_VSTVEC, 0);
                        // CSRW(CSR_VSSCRATCH, 0);
                        // CSRW(CSR_VSEPC, 0);
                        // CSRW(CSR_VSCAUSE, 0);
                        // CSRW(CSR_VSTVAL, 0);
                        CSRW(CSR_HVIP, 0);
                        vcpu_writereg(cpu()->vcpu, REG_A1, cpu()->vcpu->arch.sbi_ctx.priv); 
                        cpu()->vcpu->arch.sbi_ctx.state = STARTED;
                    } 
                    //spin_unlock(&cpu()->vcpu->arch.sbi_ctx.lock);
                } break;
                default:
                    WARNING("unknown sbi msg");
                    break;
            }
            printk("sche 3\n\r");
        }else {
            printk("sche 4\n\r");
        }
    }
}
static struct vm* vm_allocation_init(struct vm_allocation* vm_alloc) {
    struct vm *vm = vm_alloc->vm;
    vm->vcpus = vm_alloc->vcpus;
    vm->vcpuifs = vm_alloc->vcpuifs;
    vm->vcpu_to_pcpu = vm_alloc->vcpu_to_pcpu;
    return vm;
}



struct vm* vm_init(struct vm_allocation* vm_alloc, const struct vm_config* config,
    bool master, vmid_t vm_id)
{

    struct vm *vm = vm_allocation_init(vm_alloc);

    /**
     * Before anything else, initialize vm structure.
     */
    if (master) {
        vm_master_init(vm, config, vm_id);
    }

    /*
     *  Initialize each core.
     */
    vm_cpu_init(vm);

    cpu_sync_barrier(&vm->sync);

    /*
     *  Initialize each virtual core.
     */
    vm_vcpu_init(vm, config);

    cpu_sync_barrier(&vm->sync);

    /**
     * Perform architecture dependent initializations. This includes,
     * for example, setting the page table pointer and other virtualization
     * extensions specifics.
     */
    vm_arch_init(vm, config);

    /**
     * Create the VM's address space according to configuration and where
     * its image was loaded.
     */
    if (master) {
        vm_init_mem_regions(vm, config);
        vm_init_dev(vm, config);
    }

    cpu_sync_and_clear_msgs(&vm->sync);

    return vm;
}
struct vm* vm_init2(struct vm_allocation* vm_alloc, const struct vm_config* config, vmid_t vm_id)
{

    struct vm *vm = vm_allocation_init(vm_alloc);
    /**
     * Before anything else, initialize vm structure.
     */

    vm_master_init(vm, config, vm_id);
    /*
     *  Initialize each core.
     */
    //vm_cpu_init(vm);

    //cpu_sync_barrier(&vm->sync);

    /*
     *  Initialize each virtual core.
     */
    //vm_vcpu_init(vm, config);

    //cpu_sync_barrier(&vm->sync);

    /**
     * Perform architecture dependent initializations. This includes,
     * for example, setting the page table pointer and other virtualization
     * extensions specifics.
     */
    //vm_arch_init(vm, config);

    /**
     * Create the VM's address space according to configuration and where
     * its image was loaded.
     */
    vm_mem_init_start_time = CSRR(CSR_TIME);
    vm_init_mem_regions(vm, config);
    vm_mem_init_end_time = CSRR(CSR_TIME);
    vm_init_dev(vm, config);

    vm_virtio_init(vm, config);

    vm_init_windows(vm, config);
    return vm;
}
struct vm* vm_init_before_run(struct vm* vm, const struct vm_config* config) {
     /*
     *  Initialize each core.
     */
    vm_cpu_init(vm);
    //cpu_sync_barrier(&vm->sync);

    /*
     *  Initialize each virtual core.
     */
    //vm_vcpu_init(vm, config);

    //cpu_sync_barrier(&vm->sync);

      /**
     * Perform architecture dependent initializations. This includes,
     * for example, setting the page table pointer and other virtualization
     * extensions specifics.
     */
    vm_arch_init(vm, config);
    return vm;
}


void vm_msg_broadcast(struct vm* vm, struct cpu_msg* msg)
{
    for (size_t i = 0, n = 0; n < vm->cpu_num - 1; i++) {
        if (((1U << i) & vm->cpus) && (i != cpu()->id)) {
            n++;
            cpu_send_msg(i, msg);
        }
    }
}

__attribute__((weak)) cpumap_t vm_translate_to_pcpu_mask(struct vm* vm,
                                                         cpumap_t mask,
                                                         size_t len)
{
    cpumap_t pmask = 0;
    cpuid_t shift;
    for (size_t i = 0; i < len; i++) {
        if ((mask & (1ULL << i)) &&
            ((shift = vm_translate_to_pcpuid(vm, i)) != INVALID_CPUID)) {
            pmask |= (1ULL << shift);
        }
    }
    return pmask;
}

__attribute__((weak)) cpumap_t vm_translate_to_vcpu_mask(struct vm* vm,
                                                         cpumap_t mask,
                                                         size_t len)
{
    cpumap_t pmask = 0;
    vcpuid_t shift;
    for (size_t i = 0; i < len; i++) {
        if ((mask & (1ULL << i)) &&
            ((shift = vm_translate_to_vcpuid(vm, i)) != INVALID_CPUID)) {
            pmask |= (1ULL << shift);
        }
    }
    return pmask;
}

void vcpu_run(struct vcpu* vcpu)
{
    cpu()->vcpu->active = true;
    vcpu_arch_run(vcpu);
}

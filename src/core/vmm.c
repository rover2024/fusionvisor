/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <vmm.h>
#include <vm.h>
#include <config.h>
#include <cpu.h>
#include <spinlock.h>
#include <fences.h>
#include <string.h>
#include <scheduler.h>
#include <arch/csrs.h>

static struct vm_assignment {
    spinlock_t lock;
    volatile bool master;
    volatile size_t ncpus;
    cpumap_t cpus;
    struct vm_allocation vm_alloc;
    struct vm_install_info vm_install_info;
    volatile bool install_info_ready;
} vm_assign[CONFIG_VM_NUM];
static struct vm* vms[CONFIG_VM_NUM];
static volatile master_ready = false;

struct vm* get_vm_by_id(int vm_id) {
    return (struct vm*)vms[vm_id];
}

static bool vmm_assign_vcpu(bool *master, vmid_t *vm_id) {
    bool assigned = false;
    *master = false;
    /* Assign cpus according to vm affinity. */
    for (size_t i = 0; i < config.vmlist_size && !assigned; i++) {
        if (config.vmlist[i].cpu_affinity & (1UL << cpu()->id)) {
            spin_lock(&vm_assign[i].lock);
            if (!vm_assign[i].master) {
                vm_assign[i].master = true;
                vm_assign[i].ncpus++;
                vm_assign[i].cpus |= (1UL << cpu()->id);
                *master = true;
                assigned = true;
                *vm_id = i;
            } else if (vm_assign[i].ncpus <
                       config.vmlist[i].platform.cpu_num) {
                assigned = true;
                vm_assign[i].ncpus++;
                vm_assign[i].cpus |= (1UL << cpu()->id);
                *vm_id = i;
            }
            spin_unlock(&vm_assign[i].lock);
        }
    }

    cpu_sync_barrier(&cpu_glb_sync);

    /* Assign remaining cpus not assigned by affinity. */
    if (assigned == false) {
        for (size_t i = 0; i < config.vmlist_size && !assigned; i++) {
            spin_lock(&vm_assign[i].lock);
            if (vm_assign[i].ncpus <
                config.vmlist[i].platform.cpu_num) {
                if (!vm_assign[i].master) {
                    vm_assign[i].master = true;
                    vm_assign[i].ncpus++;
                    *master = true;
                    assigned = true;
                    vm_assign[i].cpus |= (1UL << cpu()->id);
                    *vm_id = i;
                } else {
                    assigned = true;
                    vm_assign[i].ncpus++;
                    vm_assign[i].cpus |= (1UL << cpu()->id);
                    *vm_id = i;
                }
            }
            spin_unlock(&vm_assign[i].lock);
        }
    }

    return assigned;
}

static bool vmm_alloc_vm(struct vm_allocation* vm_alloc, struct vm_config *config) {

    /**
     * We know that we will allocate a block aligned to the PAGE_SIZE, which
     * is guaranteed to fulfill the alignment of all types.
     * However, to guarantee the alignment of all fields, when we calculate 
     * the size of a field in the vm_allocation struct, we must align the
     * previous total size calculated until that point, to the alignment of 
     * the type of the next field.
     */

    size_t total_size = sizeof(struct vm);
    size_t vcpus_offset = ALIGN(total_size, _Alignof(struct vcpu));
    total_size = vcpus_offset + (config->platform.cpu_num * sizeof(struct vcpu));
    size_t vcpuifs_offset = ALIGN(total_size, _Alignof(struct vcpuif));
    total_size = vcpuifs_offset + (config->platform.cpu_num * sizeof(struct vcpuif));
    size_t vcpu_to_pcpu_offset = ALIGN(total_size, _Alignof(int));
    total_size = vcpu_to_pcpu_offset + (config->platform.cpu_num * sizeof(int));
    total_size = ALIGN(total_size, PAGE_SIZE);

    void* allocation = mem_alloc_page(NUM_PAGES(total_size), SEC_HYP_VM, false);
    if (allocation == NULL) {
        return false;
    }
    memset((void*)allocation, 0, total_size);

    vm_alloc->base = (vaddr_t) allocation;
    vm_alloc->size = total_size;
    vm_alloc->vm = (struct vm*) vm_alloc->base;
    vm_alloc->vcpus = (struct vcpu*) (vm_alloc->base + vcpus_offset);
    vm_alloc->vcpuifs = (struct vcpuif*) (vm_alloc->base + vcpuifs_offset);
    vm_alloc->vcpu_to_pcpu = (int*)(vm_alloc->base + vcpu_to_pcpu_offset);
    return true;
}

static struct vm_allocation* vmm_alloc_install_vm(vmid_t vm_id, bool master) {
    struct vm_allocation *vm_alloc = &vm_assign[vm_id].vm_alloc;
    struct vm_config *vm_config = &config.vmlist[vm_id];
    if (master) {
        if (!vmm_alloc_vm(vm_alloc, vm_config)) {
            ERROR("Failed to allocate vm internal structures");
        }
        vm_assign[vm_id].vm_install_info = vmm_get_vm_install_info(vm_alloc);
        fence_ord_write();
        vm_assign[vm_id].install_info_ready = true;
    } else {
        while (!vm_assign[vm_id].install_info_ready);
        vmm_vm_install(&vm_assign[vm_id].vm_install_info);
        fence_sync_write();
    }

    return vm_alloc;
}
static void vmm_init_vms() {
    for (size_t vm_id = 0; vm_id < config.vmlist_size; vm_id++) {
        struct vm_allocation *vm_alloc = &vm_assign[vm_id].vm_alloc;
        struct vm_config *vm_config = &config.vmlist[vm_id];
        if (!vmm_alloc_vm(vm_alloc, vm_config)) {
            ERROR("Failed to allocate vm internal structures");
        }
       
        vm_assign[vm_id].vm_install_info = vmm_get_vm_install_info(vm_alloc);
  
        fence_ord_write();
 
        struct vm *vm = vm_init2(vm_alloc, vm_config, vm_id);
        vms[vm_id] = vm;
        vm->abort_cpu_num = vm_config->platform.cpu_num - vm_config->platform.init_cpu_num;
        //printk("vm_id = %d, adjust addr = %lx\n", vm_id, vm_config->image.load_addr);
        //cpu_sync_barrier(&vm->sync);
        for(int vcpu_id = 0; vcpu_id < vm_config->platform.cpu_num; vcpu_id++) {
            struct vcpu *vcpu = &vm->vcpus[vcpu_id];
            vcpu->id = vcpu_id;
            vcpu->vm = vm;
            vcpu_arch_init(vcpu, vm);
            vcpu_arch_reset(vcpu, config.vmlist[vcpu->vm->id].entry);
            if(!vm_config->platform.is_cpu_static && vcpu->id == 0) {
                struct scheduler* scheduler = get_priority_scheduler(vm_config->priority);
                if(scheduler == NULL) {
                    ERROR("priority %d scheduler is null\n", vm_config->priority);
                }
                printk("vm->id = %d, vcpu->id = %d, add_vcpu to , priority = %d\n", vm->id, vcpu->id, scheduler->priority);
                scheduler->done->add_vcpu(scheduler->vcpus, vcpu);
            }
        }
        vplic_init(vm, platform.arch.plic_base);

        vm_assign[vm_id].install_info_ready = true;


    }

}
static void vmm_all_vm_install(unsigned long boot_start_time, unsigned long mem_init_finish_time) {
    if(cpu()->id != CPU_MASTER) {
        for (size_t vm_id = 0; vm_id < config.vmlist_size; vm_id++) {
            while (!vm_assign[vm_id].install_info_ready);
            vmm_vm_install(&vm_assign[vm_id].vm_install_info);
            fence_sync_write();
        }
    }
    struct vcpu* vcpu = NULL;
    if(cpu()->scheduler == NULL) {
        for (size_t vm_id = 0; vm_id < config.vmlist_size; vm_id++) {
            struct vm_config *vm_config = &config.vmlist[vm_id];
            //spin_lock(&vm_assign[vm_id].loccpus);
            if(vm_config->platform.is_cpu_static && vm_assign[vm_id].ncpus < vm_config->platform.init_cpu_num) {
                vcpu = &vm_assign[vm_id].vm_alloc.vcpus[vm_assign[vm_id].ncpus++];
                vcpu->regs.cycle = CSRR(CSR_CYCLE);
                vcpu->regs.instret = CSRR(CSR_INSTRET);
                fence_sync_write();
                if(vcpu->id == 0) {
                    vcpu->vm->pcpu_num++;
                }
                printk("cpu id = %d, get  static vcpu vm_id = %d, vcpu_id = %d\n", cpu()->id, vm_id, vcpu->id);
                //spin_unlock(&vm_assign[vm_id].lock);
                break;
            }
            //spin_unlock(&vm_assign[vm_id].lock);
        }
    }


    if(vcpu == NULL && cpu()->scheduler != NULL) {
        struct scheduler* scheduler = cpu()->scheduler;
        vcpu = scheduler->done->schedule_vcpu(scheduler->vcpus);
        if(vcpu != NULL) {
            printk("cpu id = %d, get vm_id = %d, vcpu id= %d, from scheduler\n", cpu()->id, vcpu->vm->id, vcpu->id);
        } else {
            printk("cpu_id = %d, have scheduler, but not get vcpu\n", cpu()->id);
            while(true) {
                spin_lock(&scheduler->lock);
                fence_sync();
                vcpu = scheduler->done->schedule_vcpu(scheduler->vcpus);
                if(vcpu != NULL) {
                    //printk("cpu id = %d, reget vm_id = %d vcpu id = %d !!!!!!!!!!!!!!\n", cpu()->id, vcpu->vm->id, vcpu->id);
                    vcpu->regs.cycle = CSRR(CSR_CYCLE);
                    vcpu->regs.instret = CSRR(CSR_INSTRET);
                    vplic_restore(vcpu);
                    spin_unlock(&scheduler->lock);
                    break;
                } 
                spin_unlock(&scheduler->lock);
            }
        }
    }
    if(vcpu==NULL) {
        printk("cpu id = %d, vcpu == null ready to dead loop\n", cpu()->id);
        while(true) {
            ;
        }
        while(true) {
            ;
        }
        //printk("cpu id = %d, vcpu == null out of dead loop\n", cpu()->id);
        cpu_idle();
    }
    cpu()->vcpu = vcpu;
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
    // CSRW(CSR_VSATP, 0);
    vcpu->phys_id = cpu()->id;
    //vm_init_before_run(vcpu->vm, &config.vmlist[vcpu->vm->id]);
    vm_cpu_init(vcpu->vm);
    if(cpu()->id == CPU_MASTER) {
        master_ready = true;
    }
    //printk("cpuid = %d  ready run vm->id = %d\n\r", cpu()->id, vcpu->vm->id);
    //todo hml
    //printk("11111111111111111111\n");
    unsigned long boot_end_time = CSRR(CSR_TIME);
    cpu_start_time[cpu_index(cpu()->id)] = boot_end_time;
    // 计算总启动时间
    unsigned long mem_init_time = mem_init_finish_time - boot_start_time;
    unsigned long vm_mem_init_time = vm_mem_init_end_time - vm_mem_init_start_time;
    unsigned long total_boot_time = boot_end_time - boot_start_time;
    //printk("!!!!!!!!!!!!!!!cpu id = %d, CPU_MASTER = %d,mem_init_time:%lu,vm_mem_init_start_time:%lu, vm_mem_init_end_time:%lu, vm_mem_init_time:%lu, Total boot time: %lu cycles\n",cpu()->id, CPU_MASTER, mem_init_time,vm_mem_init_start_time, vm_mem_init_end_time,vm_mem_init_time, total_boot_time);
    vcpu_run(vcpu);
}

// static void dynamic_run_vcpu() {
//     struct vcpu *vcpu = schedule_vcpu();
//     cpu()->vcpu = vcpu;
//     vcpu_run(vcpu);
// }
void vmm_init(unsigned long boot_start_time, unsigned long mem_init_finish_time)
{
    if(cpu()->id != CPU_MASTER){
        while (!master_ready);
        printk("cpu id = %d  wait for master_ready ok-----------------------------------\n", cpu()->id);
    }
    vmm_arch_init();
    vmm_io_init();
    //ipc_init();
    //cpu_sync_barrier(&cpu_glb_sync);
    if(cpu()->id == CPU_MASTER) {
        vmm_init_vms();
    }
    vmm_all_vm_install(boot_start_time, mem_init_finish_time);
    // bool master = false;
    // vmid_t vm_id = -1;
    // if (vmm_assign_vcpu(&master, &vm_id)) {
    //     struct vm_allocation *vm_alloc = vmm_alloc_install_vm(vm_id, master);
    //     struct vm_config *vm_config = &config.vmlist[vm_id];
    //     struct vm *vm = vm_init(vm_alloc, vm_config, master, vm_id);
    //     cpu_sync_barrier(&vm->sync);
    //     vcpu_run(cpu()->vcpu);
    // } else {
    //     cpu_idle();
    // }
}

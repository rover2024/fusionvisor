/**
 * SPDX-License-Identifier: Apache-2.0 
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <arch/sbi.h>
#include <arch/csrs.h>
#include <cpu.h>
#include <vm.h>
#include <bitmap.h>
#include <fences.h>
#include <hypercall.h>
#include <scheduler.h>
#include <page_table.h>
#include <config.h>
#include <dynamic_rr.h>

#define SBI_EXTID_BASE (0x10)
#define SBI_GET_SBI_SPEC_VERSION_FID (0)
#define SBI_GET_SBI_IMPL_ID_FID (1)
#define SBI_GET_SBI_IMPL_VERSION_FID (2)
#define SBI_PROBE_EXTENSION_FID (3)
#define SBI_GET_MVENDORID_FID (4)
#define SBI_GET_MARCHID_FID (5)
#define SBI_GET_MIMPID_FID (6)

#define SBI_EXTID_TIME (0x54494D45)
#define SBI_SET_TIMER_FID (0x0)

#define SBI_EXTID_IPI (0x735049)
#define SBI_SEND_IPI_FID (0x0)

#define SBI_EXTID_HSM (0x48534D)
#define SBI_HART_START_FID  (0)
#define SBI_HART_STOP_FID   (1)
#define SBI_HART_STATUS_FID   (2)

#define SBI_EXTID_RFNC (0x52464E43)
#define SBI_REMOTE_FENCE_I_FID (0)
#define SBI_REMOTE_SFENCE_VMA_FID (1)
#define SBI_REMOTE_SFENCE_VMA_ASID_FID (2)
#define SBI_REMOTE_HFENCE_GVMA_FID (3)
#define SBI_REMOTE_HFENCE_GVMA_VMID_FID (4)
#define SBI_REMOTE_HFENCE_VVMA_FID (5)
#define SBI_REMOTE_HFENCE_VVMA_ASID_FID (6)

/**
 * For now we're defining fusionvisor specific ecalls, ie, hypercall, under the
 * experimental extension id space.
 */
#define SBI_EXTID_FUSIONVISOR (0x08000ba0)
#define SBI_EXTID_MEMORY_HOTPLUG (0x08000fff)
int count = 0;
int mem_count = 0;
spinlock_t mem_count_lock= SPINLOCK_INITVAL;
unsigned long linux_end_time = 0;

unsigned long mem_hotplug_statrt_time;
// 更新滑动窗口
static void update_sliding_window(struct vm *vm, struct vm_config *vm_config, int result) {
    // 记录新结果
    int old_result = vm->window_results[vm->window_index];
    vm->window_results[vm->window_index] = result;
    
    // 更新计数
    vm->total_upset_count += result - old_result;

    //printk("result =%d, total = %d\n", result, vm->total_upset_count);
    //printk("result = %d, old_result = %d, vm->total_upset_count = %d\n", result, old_result, vm->total_upset_count);
    
    // 移动到下一个位置
    vm->window_index = (vm->window_index + 1) % vm_config->window_size;
    
    // 检查窗口是否已填满（经过window_size次记录）
    if (!vm->window_filled && vm->window_index == 0) {
        vm->window_filled = true;  // 第一次循环完成，窗口已填满
    }
}

// 判断是否触发重新分配
static bool should_trigger_reallocation(struct vm *vm, struct vm_config *vm_config) {
    // 只有在窗口填满后才开始计算
    if (!vm->window_filled) {
        return false;
    }
    
    double upset_ratio = (double)vm->total_upset_count / (double)vm_config->window_size;

    //printk("vm->total_upset_count = %d, vm_config->window_size = %d\n",vm->total_upset_count,vm_config->window_size);
    
    // 当upset比例超过阈值时触发
    return upset_ratio > vm_config->upset_threshold_ratio;
}

static inline struct sbiret sbi_ecall(long eid, long fid, long a0, long a1,
                                      long a2, long a3, long a4, long a5)
{
    long register _a0 asm("a0") = a0;
    long register _a1 asm("a1") = a1;
    long register _a2 asm("a2") = a2;
    long register _a3 asm("a3") = a3;
    long register _a4 asm("a4") = a4;
    long register _a5 asm("a5") = a5;
    long register _a6 asm("a6") = fid;
    long register _a7 asm("a7") = eid;

    asm volatile("ecall"
                 : "+r"(_a0), "+r"(_a1)
                 : "r"(_a2), "r"(_a3), "r"(_a4), "r"(_a5), "r"(_a6), "r"(_a7)
                 : "memory");

    struct sbiret ret = {.error = _a0, .value = _a1};

    return ret;
}

void sbi_console_putchar(int ch)
{
    (void)sbi_ecall(0x1, 0, ch, 0, 0, 0, 0, 0);
}

struct sbiret sbi_get_spec_version(void)
{
    return sbi_ecall(SBI_EXTID_BASE, SBI_GET_SBI_SPEC_VERSION_FID, 0, 0, 0, 0,
                     0, 0);
}
struct sbiret sbi_get_impl_id(void)
{
    return sbi_ecall(SBI_EXTID_BASE, SBI_GET_SBI_IMPL_ID_FID, 0, 0, 0, 0, 0, 0);
}
struct sbiret sbi_get_impl_version(void)
{
    return sbi_ecall(SBI_EXTID_BASE, SBI_GET_SBI_IMPL_VERSION_FID, 0, 0, 0, 0,
                     0, 0);
}
struct sbiret sbi_probe_extension(long extension_id)
{
    return sbi_ecall(SBI_EXTID_BASE, SBI_PROBE_EXTENSION_FID, extension_id, 0,
                     0, 0, 0, 0);
}
struct sbiret sbi_get_mvendorid(void)
{
    return sbi_ecall(SBI_EXTID_BASE, SBI_GET_MVENDORID_FID, 0, 0, 0, 0, 0, 0);
}
struct sbiret sbi_get_marchid(void)
{
    return sbi_ecall(SBI_EXTID_BASE, SBI_GET_MARCHID_FID, 0, 0, 0, 0, 0, 0);
}
struct sbiret sbi_get_mimpid(void)
{
    return sbi_ecall(SBI_EXTID_BASE, SBI_GET_MIMPID_FID, 0, 0, 0, 0, 0, 0);
}

struct sbiret sbi_send_ipi(const unsigned long hart_mask,
                           unsigned long hart_mask_base)
{
    return sbi_ecall(SBI_EXTID_IPI, SBI_SEND_IPI_FID, hart_mask, hart_mask_base,
                     0, 0, 0, 0);
}

struct sbiret sbi_set_timer(uint64_t stime_value)
{
    return sbi_ecall(SBI_EXTID_TIME, SBI_SET_TIMER_FID, stime_value, 0, 0, 0, 0,
                     0);
}

struct sbiret sbi_remote_fence_i(const unsigned long hart_mask,
                                 unsigned long hart_mask_base)
{
    return sbi_ecall(SBI_EXTID_RFNC, SBI_REMOTE_FENCE_I_FID, hart_mask,
                     hart_mask_base, 0, 0, 0, 0);
}

struct sbiret sbi_remote_sfence_vma(const unsigned long hart_mask,
                                    unsigned long hart_mask_base,
                                    unsigned long start_addr,
                                    unsigned long size)
{
    return sbi_ecall(SBI_EXTID_RFNC, SBI_REMOTE_SFENCE_VMA_FID, hart_mask,
                     hart_mask_base, start_addr, size, 0, 0);
}

struct sbiret sbi_remote_hfence_gvma(const unsigned long hart_mask,
                                     unsigned long hart_mask_base,
                                     unsigned long start_addr,
                                     unsigned long size)
{
    return sbi_ecall(SBI_EXTID_RFNC, SBI_REMOTE_HFENCE_GVMA_FID, hart_mask,
                     hart_mask_base, start_addr, size, 0, 0);
}

struct sbiret sbi_remote_hfence_gvma_vmid(const unsigned long hart_mask,
                                          unsigned long hart_mask_base,
                                          unsigned long start_addr,
                                          unsigned long size,
                                          unsigned long vmid)
{
    return sbi_ecall(SBI_EXTID_RFNC, SBI_REMOTE_HFENCE_GVMA_VMID_FID, hart_mask,
                     hart_mask_base, start_addr, size, vmid, 0);
}

struct sbiret sbi_remote_hfence_vvma_asid(const unsigned long hart_mask,
                                          unsigned long hart_mask_base,
                                          unsigned long start_addr,
                                          unsigned long size,
                                          unsigned long asid)
{
    return sbi_ecall(SBI_EXTID_RFNC, SBI_REMOTE_HFENCE_VVMA_ASID_FID, hart_mask,
                     hart_mask_base, start_addr, size, asid, 0);
}

struct sbiret sbi_remote_hfence_vvma(const unsigned long hart_mask,
                                     unsigned long hart_mask_base,
                                     unsigned long start_addr,
                                     unsigned long size)
{
    return sbi_ecall(SBI_EXTID_RFNC, SBI_REMOTE_HFENCE_VVMA_FID, hart_mask,
                     hart_mask_base, start_addr, size, 0, 0);
}

struct sbiret sbi_hart_start(unsigned long hartid, unsigned long start_addr,
                             unsigned long priv)
{
    return sbi_ecall(SBI_EXTID_HSM, SBI_HART_START_FID, hartid,
                     start_addr, priv, 0, 0, 0);    
}

struct sbiret sbi_hart_stop()
{
    return sbi_ecall(SBI_EXTID_HSM, SBI_HART_STOP_FID, 0,
                     0, 0, 0, 0, 0);   
}

struct sbiret sbi_hart_status(unsigned long hartid)
{
    return sbi_ecall(SBI_EXTID_HSM, SBI_HART_STATUS_FID, hartid,
                     0, 0, 0, 0, 0);   
}

static unsigned long ext_table[] = {SBI_EXTID_BASE,
                                    SBI_EXTID_TIME,
                                    SBI_EXTID_IPI,
                                    SBI_EXTID_RFNC,
                                    SBI_EXTID_HSM};

static const size_t NUM_EXT = sizeof(ext_table) / sizeof(unsigned long);

enum SBI_MSG_EVENTS { SEND_IPI, HART_START };

void sbi_msg_handler(uint32_t event, uint64_t data);
CPU_MSG_HANDLER(sbi_msg_handler, SBI_MSG_ID);

void sbi_msg_handler(uint32_t event, uint64_t data)
{
    //printk("sbi_msg_handler----------------------------------------cpuid = %d\n\r", cpu()->id);
    switch (event) {
        case SEND_IPI:
            //printk("sbi_msg_handler******************************\n\r");
            //CSRS(CSR_HVIP, HIP_VSSIP);
            //vcpuid_t vcpu_id = data;
            //struct vcpu* vcpu = &cpu()->vcpu->vm->vcpus[vcpu_id];
            cpu()->vcpu->regs.hvip |= HIP_VSSIP;
            break;
        case HART_START: {
            //printk("HART_START\n\r");
            spin_lock(&cpu()->vcpu->arch.sbi_ctx.lock);
            if(cpu()->vcpu->arch.sbi_ctx.state == START_PENDING) {
                vcpu_arch_reset(cpu()->vcpu, cpu()->vcpu->arch.sbi_ctx.start_addr);
                vcpu_writereg(cpu()->vcpu, REG_A1, cpu()->vcpu->arch.sbi_ctx.priv); 
                CSRW(sscratch, &cpu()->vcpu->regs);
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
                cpu()->vcpu->arch.sbi_ctx.state = STARTED;
                if(config.vmlist[cpu()->vcpu->vm->id].platform.is_cpu_static) {
                    cpu()->vcpu->regs.cycle = CSRR(CSR_CYCLE);
                    cpu()->vcpu->regs.instret = CSRR(CSR_INSTRET);
                    cpu()->vcpu->vm->cpus |= (1UL << cpu()->id);
                    cpu()->vcpu->vm->pcpu_num++;
                }
                if(cpu()->vcpu->vm->abort_cpu_num == 0) {
                    unsigned long time = CSRR(CSR_TIME);
                    printk("cpuid = %d, vmid = %d, vcpuid = %d, static_start_time = %lu, end_time = %lu, static cpu up finish time = %lu\n",cpu()->id, cpu()->vcpu->vm->id, cpu()->vcpu->id,static_start_time, time, time - static_start_time);
                    printk("linux_start_time = %lu, linux_end_time = %lu, linux finish time = %lu\n", linux_start_time, linux_end_time, linux_end_time - linux_start_time);
                }
                
            } else {
                printk("111cpu id = %d, vm id = %d, vcpu_id = %d\n", cpu()->id, cpu()->vcpu->vm->id, cpu()->vcpu->id);
                ERROR("HART_START FAIL state = %d\n", cpu()->vcpu->arch.sbi_ctx.state);
            }
            spin_unlock(&cpu()->vcpu->arch.sbi_ctx.lock);
        } break;
        default:
            WARNING("unknown sbi msg");
            break;
    }
}

struct sbiret sbi_time_handler(unsigned long fid)
{
    if (fid != SBI_SET_TIMER_FID) return (struct sbiret){SBI_ERR_NOT_SUPPORTED};
    if(cpu()->vcpu->vm->config->platform.is_cpu_static) {
        uint64_t stime_value = vcpu_readreg(cpu()->vcpu, REG_A0);
        //printk("vm_id = %d, stime_value: %d\n\r", cpu()->vcpu->vm->id, stime_value);
        sbi_set_timer(stime_value);  // assumes always success
        CSRS(sie, SIE_STIE);

    } else {
        if(!cpu()->is_time_int_enable) {
            cpu()->is_time_int_enable = true;
    
            sbi_set_timer(CSRR(time) + caculate_cycles(cpu()->vcpu->vm->rr.current_ts_ms));  // assumes always success
     
            CSRS(sie, SIE_STIE);
            cpu()->vcpu->regs.cycle = CSRR(CSR_CYCLE);
            cpu()->vcpu->regs.instret = CSRR(CSR_INSTRET);
        }
    }
    // uint64_t stime_value = vcpu_readreg(cpu()->vcpu, REG_A0);
    // //printk("vm_id = %d, stime_value: %d\n\r", cpu()->vcpu->vm->id, stime_value);
    // sbi_set_timer(stime_value);  // assumes always success
 
    cpu()->vcpu->regs.hvip &= ~(HIP_VSTIP);
    
    return (struct sbiret){SBI_SUCCESS};
}

void sbi_timer_irq_handler()
{
    // if(cpu()->vcpu->id == 0) {
    //     mem_count++;
    //     // if(mem_count % 300 == 0) {
    //     //     printk("mem_count = %d------------------------------------------\n", mem_count);
    //     // }
    //     if(mem_count == 550) {
    //         printk("inject mem_hotplug irq cpu->id = %d, vcpu->id = %d\n", cpu()->id, cpu()->vcpu->id);
    //         mem_hotplug_statrt_time = CSRR(CSR_TIME);
    //         vcpu_inject_hw_irq(cpu()->vcpu, 47);
    //     }
    // }

    //printk("irq time = %ld, cpu_id = %d\n", CSRR(time), cpu()->id);
    struct vm_config *vm_config = cpu()->vcpu->vm->config;
    if(!vm_config->platform.is_cpu_static) {
        struct vm *before_vm = cpu()->vcpu->vm;
        before_vm->rr.cycle += (CSRR(CSR_CYCLE) - cpu()->vcpu->regs.cycle);
        before_vm->rr.instret += (CSRR(CSR_INSTRET) - cpu()->vcpu->regs.instret);
        if((++before_vm->rr.count) == IPC_COUNT) {
            //double dt_ipc = 0.0;
            double dt_ipc = update_ipc_history(&before_vm->rr);
            update_dynamic_ts(&before_vm->rr);
            before_vm->rr.instret = 0;
            before_vm->rr.cycle = 0;
            before_vm->rr.count = 0;

            struct scheduler* scheduler = cpu()->scheduler;
            if(vm_config->enable_rebalance && scheduler->enable_rebalance == true && scheduler->priority == SCHED_HIGH_PRIORITY && scheduler->status == NORMAL) {
                spin_lock(&scheduler->lock);
                
                
                // 确定当前状态
                int current_state;
                if(dt_ipc > scheduler->ipc_upper_bound) {
                    current_state = 1; // upset
                } else if(dt_ipc < scheduler->ipc_lower_bound) { 
                    current_state = 2; // good
                } else {
                    current_state = 0; // normal
                }
    
                //printk("current_state = %d\n", current_state);
                
                // 更新滑动窗口
                // 移除旧数据的影响（只有在窗口已填满时）
                if(scheduler->window_filled) {
                    int old_state = scheduler->window_results[scheduler->window_index];
                    if(old_state == 1) {
                        scheduler->total_upset_count--;
                    } else if(old_state == 2) {
                        scheduler->total_good_count--;
                    }
                }
                
                // 添加新数据
                scheduler->window_results[scheduler->window_index] = current_state;
                if(current_state == 1) {
                    scheduler->total_upset_count++;
                    //printk("upset_count++, = %d;\n", scheduler->total_upset_count);
                } else if(current_state == 2) {
                    scheduler->total_good_count++;
                }
                
                // 更新索引并检查窗口是否填满
                scheduler->window_index++;
                if(scheduler->window_index >= scheduler->window_size) {
                    scheduler->window_index = 0; // 循环回到开头
                    scheduler->window_filled = true; // 标记窗口已填满
                }
                
                // 只有在窗口填满后才开始决策
                if(scheduler->window_filled) {
                    double upset_ratio = scheduler->total_upset_count / scheduler->window_size;
                    double good_ratio = scheduler->total_good_count / scheduler->window_size;
                    
                    // 根据比例阈值决定是否调整CPU
                    if(scheduler->curr_cpu_num < scheduler->max_cpu_num && upset_ratio >= scheduler->upset_threshold_ratio) {
                        // 需要增加CPU
                        struct scheduler* low_priority_scheduler = get_priority_scheduler(SCHED_LOW_PRIORITY);
                        spin_lock(&low_priority_scheduler->lock);
                        if(low_priority_scheduler->curr_cpu_num > low_priority_scheduler->min_cpu_num && 
                        low_priority_scheduler->status == NORMAL) {
                            send_reallocate_msg_dynamic(scheduler, low_priority_scheduler);
                        }
                        spin_unlock(&low_priority_scheduler->lock);
                    } else if(scheduler->curr_cpu_num > scheduler->min_cpu_num && good_ratio >= scheduler->good_threshold_ratio) {
                        // 需要减少CPU
                        struct scheduler* low_priority_scheduler  = get_priority_scheduler(SCHED_LOW_PRIORITY);
                        spin_lock(&low_priority_scheduler->lock);
                        if(scheduler->curr_cpu_num > scheduler->boot_cpu_num && low_priority_scheduler->status == NORMAL) {
                            scheduler->cpus &= ~(1UL << cpu()->id);
                            scheduler->curr_cpu_num--;
                            low_priority_scheduler->cpus |= (1UL << cpu()->id);
                            low_priority_scheduler->curr_cpu_num++;
                        
    
                            scheduler->window_index = 0;
                            scheduler->total_upset_count = 0;
                            scheduler->total_good_count = 0;
                            scheduler->window_filled = false;
                
                            cpu()->vcpu->active = false;
                            cpu()->vcpu->vm->cpus &= ~(1UL << cpu()->id);
                            cpu()->scheduler->done->add_vcpu(cpu()->scheduler->vcpus, cpu()->vcpu);
                            
                            struct vcpu* vcpu = low_priority_scheduler->done->schedule_vcpu(low_priority_scheduler->vcpus);
                            vcpu->phys_id = cpu()->id;
                            cpu()->vcpu = vcpu;
                            cpu()->scheduler = low_priority_scheduler;
                
                            struct vm* vm = vcpu->vm;
                            vm->cpus |= (1UL << cpu()->id);
                        
                            CSRW(sscratch, &vcpu->regs);
                            cpu()->vcpu->regs.hvip |= HIP_VSTIP;
                            //CSRC(sie, SIE_STIE);
                            vplic_restore(cpu()->vcpu);
                            fence_sync_write();
                            printk("high scheduler reduce cpu finishi\n");
                        }
                        spin_unlock(&low_priority_scheduler->lock);
                    }
                }
                spin_unlock(&scheduler->lock);
            }
        }


        struct vcpu* vcpu = NULL;
        vcpu = cpu()->scheduler->done->schedule_vcpu(cpu()->scheduler->vcpus);
        if(vcpu != NULL) {
            //printk("sbi_timer_irq_handler timer int schedule next vcpu_id = %d\n\r", vcpu->id);
            //printk("sbi_timer_irq_handler cpu_id = %d, next vm_id = %d sepc = %lx\n\r", cpu()->id, vcpu->vm->id, vcpu->regs.sepc);
            //vcpu_store_csr(cpu()->vcpu);
            cpu()->vcpu->active = false;
            cpu()->vcpu->vm->cpus &= ~(1UL << cpu()->id);
            cpu()->scheduler->done->add_vcpu(cpu()->scheduler->vcpus, cpu()->vcpu);
            
            vcpu->phys_id = cpu()->id;
            cpu()->vcpu = vcpu;
            struct vm* vm = vcpu->vm;
            vm->cpus |= (1UL << cpu()->id);
        
            CSRW(sscratch, &vcpu->regs);

            vplic_restore(vcpu);
            fence_sync();
            //printk("sche 2\n\r");
            //vcpu_msg_handler();
            //printk("sche 33\n\r");
            //vcpu_restore_csr(vcpu);
        
            //vplic_init(vm, platform.arch.plic_base);
        }else {
            //printk("sepc = %lx\n\r", cpu()->vcpu->regs.sepc);
        }
        cpu()->vcpu->regs.cycle = CSRR(CSR_CYCLE);
        cpu()->vcpu->regs.instret = CSRR(CSR_INSTRET);
    } else if(cpu()->vcpu->vm->config->enable_rebalance){ // static alloc

        struct vm* vm = cpu()->vcpu->vm;
        vm->cycle += (CSRR(CSR_CYCLE) - cpu()->vcpu->regs.cycle);
        vm->instret += (CSRR(CSR_INSTRET) - cpu()->vcpu->regs.instret);
        if(cpu()->vcpu->id == 0 && vm->pcpu_num < vm_config->platform.cpu_num) {
            vm->ipc_count++;
            if(vm->ipc_count > 200) {
                vm->ipc_count = 0;
                double ipc = (double)vm->instret / (double)vm->cycle;
                //printk("instret = %lu, cycle = %lu\n", vm->instret, vm->cycle);
                vm->cycle = 0;
                vm->instret = 0;
                
                int window_result = 0;  // 默认正常
                
                if(vm->reallocate_status == NORMAL && ipc > vm_config->ipc_upper_bound) {               
                    window_result = 1;  // 标记为upset

                }
                // 更新滑动窗口
                update_sliding_window(vm, vm_config, window_result);
                
                // 检查是否需要触发重新分配（只有在窗口填满后才检查）
                if(should_trigger_reallocation(vm, vm_config)) {
                    //printk("trigger reallocation-------------------------------\n");
                    struct scheduler* low_priority_scheduler = get_priority_scheduler(SCHED_LOW_PRIORITY);
                    spin_lock(&low_priority_scheduler->lock);
                    if(low_priority_scheduler->curr_cpu_num > low_priority_scheduler->min_cpu_num && 
                    low_priority_scheduler->status == NORMAL) {
                        send_reallocate_msg_static(low_priority_scheduler);
                    }
                    spin_unlock(&low_priority_scheduler->lock);
                } 
            }

        }
        cpu()->vcpu->regs.cycle = CSRR(CSR_CYCLE);
        cpu()->vcpu->regs.instret = CSRR(CSR_INSTRET);

    }
    //printk("sbi_timer_irq_handler\n\r");

    //CSRS(CSR_HVIP, HIP_VSTIP);
    if(cpu()->vcpu->vm->config->platform.is_cpu_static) {
        //printk("sbi_timer_irq_handler cpu_id = %d, next vm_id = %d sepc = %lx\n\r", cpu()->id, cpu()->vcpu->vm->id, cpu()->vcpu->regs.sepc);
        CSRC(sie, SIE_STIE);
    }else {
        size_t cycles =  caculate_cycles(cpu()->vcpu->vm->rr.current_ts_ms);
        //printk("vm_id = %d, cycles = %ld\n", cpu()->vcpu->vm->id, cycles);
        unsigned long time = CSRR(time) + cycles;
        sbi_set_timer(time);
        //printk("next irq time = %ld\n", time);
    }
    cpu()->vcpu->regs.hvip |= HIP_VSTIP;
    //CSRC(sie, SIE_STIE);
}

struct sbiret sbi_ipi_handler(unsigned long fid)
{
    if (fid != SBI_SEND_IPI_FID) return (struct sbiret){SBI_ERR_NOT_SUPPORTED};

    unsigned long hart_mask = vcpu_readreg(cpu()->vcpu, REG_A0);
    unsigned long hart_mask_base = vcpu_readreg(cpu()->vcpu, REG_A1);

    struct cpu_msg msg = {
        .handler = SBI_MSG_ID,
        .event = SEND_IPI,
    };

    for (size_t i = 0; i < sizeof(hart_mask) * 8; i++) {
        if (bitmap_get((bitmap_t*)&hart_mask, i)) {
            vcpuid_t vhart_id = hart_mask_base + i;
            //msg.data = vhart_id;
            // struct vcpu* vcpu = vm_get_vcpu(cpu()->vcpu->vm, vhart_id);
            // vcpu_send_msg(vcpu->vm, vcpu->id, &msg);
            if(cpu()->vcpu->vm->config->platform.is_cpu_static) {
                cpuid_t phart_id = vm_translate_to_pcpuid(cpu()->vcpu->vm, vhart_id);
                //cpuid_t phart_id = cpu()->vcpu->vm->vcpus[vhart_id].phys_id;
                if(phart_id != INVALID_CPUID) {
                    //printk("static cpu send ipi msg vm_id = %d, cpu_id = %d, target_cpu_id = %d target vcpu_id = %d\n\r", cpu()->vcpu->vm->id, cpu()->id, phart_id, vhart_id);
                    cpu_send_msg(phart_id, &msg);
                    //printk("22222222222222222222\n\r\n\r");
                }else {
                    printk(" invalid phart_id = %d, current__cpu_id  = %d vm_id = %d\n\r", phart_id, cpu()->id, cpu()->vcpu->vm->id);
                    ERROR("invalid phart\n");
                }
            } else {
                //printk("dynamic ipi to vcpu_id %d\n", vhart_id);
                struct vcpu *vcpu = vm_get_vcpu(cpu()->vcpu->vm, vhart_id);
                vcpu->regs.hvip |= HIP_VSSIP;
                fence_sync();
            }
        }
    }

    return (struct sbiret){SBI_SUCCESS};
}

struct sbiret sbi_base_handler(unsigned long fid)
{
    struct sbiret ret = {.error = SBI_SUCCESS};
    unsigned long extid = vcpu_readreg(cpu()->vcpu, REG_A0);

    switch (fid) {
        case SBI_GET_SBI_SPEC_VERSION_FID:
            ret.value = 2;
            break;
        case SBI_PROBE_EXTENSION_FID:
            ret.value = 0;
            for (size_t i = 0; i < NUM_EXT; i++) {
                if (ext_table[i] == extid) {
                    ret.value = extid;
                }
            }
            break;
        default:
            break;
            /**
             * Implement sbi and hw implementation version and id.
             */
    }

    return ret;
}

struct sbiret sbi_rfence_handler(unsigned long fid)
{
    struct sbiret ret;

    unsigned long hart_mask = vcpu_readreg(cpu()->vcpu, REG_A0);
    unsigned long hart_mask_base = vcpu_readreg(cpu()->vcpu, REG_A1);
    unsigned long start_addr = vcpu_readreg(cpu()->vcpu, REG_A2);
    unsigned long size = vcpu_readreg(cpu()->vcpu, REG_A3);
    unsigned long asid = vcpu_readreg(cpu()->vcpu, REG_A4);

    const size_t hart_mask_width = sizeof(hart_mask) * 8;
    if ((hart_mask_base != 0) && ((hart_mask_base >= hart_mask_width) ||
        (bitmap_find_nth((bitmap_t*)&hart_mask, hart_mask_width, 1,
                        hart_mask_width - hart_mask_base, true) > 0))) {
        WARNING("sbi invalid hart_mask");
        return (struct sbiret){SBI_ERR_INVALID_PARAM};
    }

    hart_mask = hart_mask >> hart_mask_base;

    unsigned long phart_mask = vm_translate_to_pcpu_mask(
        cpu()->vcpu->vm, hart_mask, sizeof(hart_mask) * 8);
    switch (fid) {
        case SBI_REMOTE_FENCE_I_FID:
            //printk("sbi_remote_fence_i phart_mask = %lx\n\r", phart_mask);
            ret = sbi_remote_fence_i(phart_mask, 0);
            break;
        case SBI_REMOTE_SFENCE_VMA_FID:
            //printk("sbi_remote_hfence_vvma phart_mask = %lx, start_addr = %lx, size = %d\n\r", phart_mask, start_addr, size);
            ret = sbi_remote_hfence_vvma(phart_mask, 0, start_addr, size);
            break;
        case SBI_REMOTE_SFENCE_VMA_ASID_FID:
            //printk("remote fence phart_mask = 0x%lx, start_addr = 0x%lx, size = 0x%lx, asid = 0x%lx\n\r", phart_mask, start_addr, size, asid);
            ret = sbi_remote_hfence_vvma_asid(phart_mask, 0, start_addr, size, asid);
            break;
        default:
            ret.error = SBI_ERR_NOT_SUPPORTED;
    }

    return ret;
}

struct sbiret sbi_hsm_start_handler() { 
    struct sbiret ret;
    struct vm *vm = cpu()->vcpu->vm;
    if(vm->config->platform.is_cpu_static == true && vm->abort_cpu_num > 0 && vm->pcpu_num >= vm->config->platform.init_cpu_num) {
        cpu()->vcpu->vm->abort_cpu_num--;
        ret.error = SBI_ERR_FAILURE;
        printk("cpu id = %d, vm->pcpu_num = %d, abort_cpu_num = %d, start abort\n", cpu()->id, vm->pcpu_num, cpu()->vcpu->vm->abort_cpu_num);
        return ret;
    }
    vcpuid_t vhart_id = vcpu_readreg(cpu()->vcpu, REG_A0);
    
    if(vhart_id == cpu()->vcpu->id){
        ret.error = SBI_ERR_ALREADY_AVAILABLE;
        printk("vcpu already ok vhart_id = %d\n", vhart_id);
    } else {
        struct vcpu *vcpu = vm_get_vcpu(cpu()->vcpu->vm, vhart_id);
        if(vcpu == NULL) {
            ret.error = SBI_ERR_INVALID_PARAM;
            printk("vcpu is null vm id= %d, vcpu id = %d\n", cpu()->vcpu->vm->id, vhart_id);
        } else { 
            spin_lock(&vcpu->arch.sbi_ctx.lock);
            //printk("vcpu_id = %d, hsm start vcpu->arch.sbi_ctx.state = %d\n", vcpu->id, vcpu->arch.sbi_ctx.state);
            if (vcpu->arch.sbi_ctx.state == STARTED) {
                ret.error = SBI_ERR_ALREADY_AVAILABLE;
            } else if (vcpu->arch.sbi_ctx.state != STOPPED) {
                ret.error = SBI_ERR_FAILURE;
            } else {
                //printk("start 1\n\r");
                //printk("current vcpu sepc = %lx\n\r", cpu()->vcpu->regs.sepc);
                vaddr_t start_addr = vcpu_readreg(cpu()->vcpu, REG_A1);
                unsigned priv = vcpu_readreg(cpu()->vcpu, REG_A2);
                vcpu->arch.sbi_ctx.state = START_PENDING;
                vcpu->arch.sbi_ctx.start_addr = start_addr;
                //printk("start addr = 0x%lx\n", start_addr);
                vcpu->arch.sbi_ctx.priv = priv;
                //printk("ctx.priv = %lx\n\r", priv);
                //printk("vcpu priv = %lx\n", vcpu->arch.sbi_ctx.priv);
                //printk("start 2\n\r");

                //printk("restart cpu_id = %d vm_id = %d, vcpu_id = %d\n", cpu()->id, cpu()->vcpu->vm->id, cpu()->vcpu->id);

                if(config.vmlist[cpu()->vcpu->vm->id].platform.is_cpu_static) {
                    //printk("static hart start vmid = %d, vcpu_id = %d, start cpu = %d\n",vcpu->vm->id, vcpu->id, vcpu->phys_id);
                    struct cpu_msg msg = {
                        .handler = SBI_MSG_ID,
                        .event = HART_START,
                        .data = 0xdeadbeef
                    };
                    cpu_send_msg(vcpu->phys_id, &msg);
                } else {
                    //printk("dynamic hart start vmid = %d, vcpu_id = %d\n",vcpu->vm->id, vcpu->id);
                    vcpu_arch_reset(vcpu, vcpu->arch.sbi_ctx.start_addr);
                    vcpu_writereg(vcpu, REG_A1, vcpu->arch.sbi_ctx.priv); 
                    
                    vcpu->arch.sbi_ctx.state = STARTED;
                    cpu()->scheduler->done->add_vcpu(cpu()->scheduler->vcpus, vcpu);
                    printk("vmid = %d, vcpuid = %d add to scheduler\n", vcpu->vm->id, vcpu->id);
                    fence_sync();
                }
                fence_sync_write();
                //printk("start 5\n\r");
                //printk("current cpu_id=%d\n\r", cpu()->id);
                ret.error = SBI_SUCCESS; 
            }
            //printk("start 5-1\n\r");
            spin_unlock(&vcpu->arch.sbi_ctx.lock);
            //printk("start 5-2\n\r");
       }
       //printk("start 6\n\r");
   }
   //printk("start 7\n\r");

    return ret;
}
struct sbiret sbi_hsm_stop_handler() {
    struct sbiret ret;
    // vcpuid_t vhart_id = vcpu_readreg(cpu()->vcpu, REG_A0);
    // struct vcpu *vhart = vm_get_vcpu(cpu()->vcpu->vm, vhart_id);
    struct vcpu* vhart = cpu()->vcpu;
    vhart->arch.sbi_ctx.state = STOPPED;
    if(vhart != NULL) { 
        printk("vcpu_id = %d, sbi_hsm_stop_handler success\n", vhart->id);
        ret.error = SBI_SUCCESS;
        ret.value = vhart->arch.sbi_ctx.state;
    } else {
        ret.error = SBI_ERR_INVALID_PARAM;
    }


    return ret;
}
struct sbiret sbi_hsm_status_handler() {

    struct sbiret ret;
    vcpuid_t vhart_id = vcpu_readreg(cpu()->vcpu, REG_A0);
    struct vcpu *vhart = vm_get_vcpu(cpu()->vcpu->vm, vhart_id);
    printk("sbi_hsm_status_handler\n\r");
    if(vhart != NULL) { 
        ret.error = SBI_SUCCESS;
        ret.value = vhart->arch.sbi_ctx.state;
    } else {
        ret.error = SBI_ERR_INVALID_PARAM;
    }


    return ret;
}

struct sbiret sbi_hsm_handler(unsigned long fid){

    struct sbiret ret;

    switch(fid) {
        case SBI_HART_START_FID:
            //printk("cpu_id = %d, sbi_hsm_start_handler\n", cpu()->id);
            ret = sbi_hsm_start_handler();
            //printk("sbi_hsm_start_handler finishi\n\r");
        break;
        case SBI_HART_STOP_FID:
            printk("cpu_id = %d, sbi_hsm_stop_handler\n", cpu()->id);
            ret = sbi_hsm_stop_handler(); 
            cpu_arch_idle();
            printk("sbi_hsm_stop_handler finishi\n\r");
            break;
        case SBI_HART_STATUS_FID:
            printk("cpu_id = %d, sbi_hsm_status_handler\n", cpu()->id);
            ret = sbi_hsm_status_handler(); 
            printk("sbi_hsm_status_handler finishi\n\r");
        break;
        default:
            printk("sbi_hsm_handler default fid = %d\n\r", fid);
            ret.error = SBI_ERR_NOT_SUPPORTED;
   }

   return ret; 
}

struct sbiret sbi_fusionvisor_handler(unsigned long fid){

   struct sbiret ret;

   ret.error = hypercall(fid);

   return ret;
}

struct sbiret sbi_memory_hotplug_handler(unsigned long fid){

    struct sbiret ret;
 
    ret.error = hypercall(fid);
 
    return ret;
 }

size_t sbi_vs_handler()
{
    unsigned long extid = vcpu_readreg(cpu()->vcpu, REG_A7);
    unsigned long fid = vcpu_readreg(cpu()->vcpu, REG_A6);
    struct sbiret ret;

    switch (extid) {
        case SBI_EXTID_BASE:

            ret = sbi_base_handler(fid);
            break;
        case SBI_EXTID_TIME:

            ret = sbi_time_handler(fid);
            break;
        case SBI_EXTID_IPI:
            
            ret = sbi_ipi_handler(fid);
            //printk("44444444444\n\r\n\r");
            break;
        case SBI_EXTID_RFNC:
            ret = sbi_rfence_handler(fid);
            break;
        case SBI_EXTID_HSM:
            linux_end_time = CSRR(CSR_TIME);
            ret = sbi_hsm_handler(fid);

            break;
        case SBI_EXTID_FUSIONVISOR:
            ret = sbi_fusionvisor_handler(fid);
            break;
        case SBI_EXTID_MEMORY_HOTPLUG:
            //printk("SBI_EXTID_MEMORY_HOTPLUG\n");
            ret = sbi_memory_hotplug_handler(fid);
            break;
        default:
            WARNING("guest issued unsupport sbi extension call (%d)",
                    extid);
            ret.value = SBI_ERR_NOT_SUPPORTED;
    }

    vcpu_writereg(cpu()->vcpu, REG_A0, ret.error);
    vcpu_writereg(cpu()->vcpu, REG_A1, ret.value);
    return 4;
}

void sbi_init()
{
    struct sbiret ret;

    ret = sbi_get_spec_version();

    if (ret.error != SBI_SUCCESS || ret.value < 2) {
        ERROR("not supported SBI spec version: 0x%x", ret.value);
    }

    for (size_t i = 0; i < NUM_EXT; i++) {
        ret = sbi_probe_extension(ext_table[i]);
        if (ret.error != SBI_SUCCESS || ret.value == 0) {
            ERROR("sbi does not support ext 0x%x", ext_table[i]);
        }
    }

    interrupts_reserve(TIMR_INT_ID, sbi_timer_irq_handler);
}

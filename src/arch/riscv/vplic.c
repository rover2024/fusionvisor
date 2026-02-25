/**
 * SPDX-License-Identifier: Apache-2.0 
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <arch/vplic.h>
#include <cpu.h>
#include <emul.h>
#include <mem.h>
#include <vm.h>
#include <interrupts.h>
#include <arch/csrs.h>
#include <fences.h>
#include <config.h>

static struct plic_cntxt vplic_plat_id_to_vcntxt(int vcntxt_id)
{
    struct plic_cntxt vcntxt;
    vcntxt.mode = (vcntxt_id%PLAT_PLIC_CNTXT_PER_HART) == 0 ? PRIV_M : PRIV_S; 
    vcntxt.hart_id = vcntxt_id / PLAT_PLIC_CNTXT_PER_HART;
    return vcntxt;
}
//todo hml 这个废弃了
// static int vplic_vcntxt_to_pcntxt(struct vcpu *vcpu, int vcntxt_id)
// {
//     struct plic_cntxt vcntxt = vplic_plat_id_to_vcntxt(vcntxt_id);
//     struct plic_cntxt pcntxt;

//     int pcntxt_id = -1;
//     pcntxt.mode = vcntxt.mode;
//     pcntxt.hart_id = vm_translate_to_pcpuid(vcpu->vm, vcntxt.hart_id);
//     if (pcntxt.hart_id != INVALID_CPUID) {
//         pcntxt_id = plic_plat_cntxt_to_id(pcntxt);
//     }

//     return pcntxt_id;
// }

static bool vplic_vcntxt_valid(struct vcpu *vcpu, int vcntxt_id) {
    struct plic_cntxt vcntxt = vplic_plat_id_to_vcntxt(vcntxt_id);
    return vcntxt_id < vcpu->vm->arch.vplic.cntxt_num && vcntxt.mode <= PRIV_S ;
}

static bool vplic_get_pend(struct vcpu* vcpu, irqid_t id)
{
    bool ret = false;
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    if (id <= PLIC_MAX_INTERRUPTS) ret = bitmap_get(vplic->pend, id);
    return ret;
}

static bool vplic_get_act(struct vcpu* vcpu, irqid_t id)
{
    bool ret = false;
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    if (id <= PLIC_MAX_INTERRUPTS) ret = bitmap_get(vplic->act, id);
    return ret;
}

static bool vplic_get_enbl(struct vcpu* vcpu, int vcntxt, irqid_t id)
{
    bool ret = false;
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    if (id <= PLIC_MAX_INTERRUPTS) ret = !!bitmap_get(vplic->enbl[vcntxt], id);
    return ret;
}


static uint32_t vplic_get_prio(struct vcpu *vcpu, irqid_t id)
{
    uint32_t ret = 0;
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    if (id <= PLIC_MAX_INTERRUPTS) ret = vplic->prio[id];
    return ret;
}


void vplic_set_hw(struct vm *vm, irqid_t id)
{
    if (id <= PLIC_MAX_INTERRUPTS) {
        bitmap_set(vm->arch.vplic.hw,id);
    }
}

static bool vplic_get_hw(struct vcpu* vcpu, irqid_t id)
{
    bool ret = false;
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    if (id <= PLIC_MAX_INTERRUPTS) ret = bitmap_get(vplic->hw, id);
    return ret;
}

static uint32_t vplic_get_theshold(struct vcpu* vcpu, int vcntxt) 
{
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    return vplic->threshold[vcntxt];
}

static irqid_t vplic_next_pending(struct vcpu *vcpu, int vcntxt)
{
    uint32_t max_prio = 0;
    irqid_t int_id = 0;

    for (size_t i = 0; i <= PLIC_MAX_INTERRUPTS; i++) {
        if (vplic_get_pend(vcpu, i) && !vplic_get_act(vcpu, i) && 
            vplic_get_enbl(vcpu, vcntxt, i)) {

            uint32_t prio = vplic_get_prio(vcpu,i);
            if (prio > max_prio) {
                max_prio = prio;
                int_id = i;
            }
        }
    }

    if (max_prio > vplic_get_theshold(vcpu, vcntxt))
        return int_id;
    else
        return 0;
}

enum {UPDATE_HART_LINE};
static void vplic_ipi_handler(uint32_t event, uint64_t data);
CPU_MSG_HANDLER(vplic_ipi_handler, VPLIC_IPI_ID);
//todo hml
static int vplic_plat_vcntxt_to_id(struct plic_cntxt cntxt){
    if(cntxt.mode != PRIV_M && cntxt.mode != PRIV_S) return -1;
    return (cntxt.hart_id*PLAT_PLIC_CNTXT_PER_HART) + (cntxt.mode == PRIV_M ? 0 : 1);
}

void vplic_update_hart_line(struct vcpu* vcpu, int vcntxt) 
{
    //int pcntxt_id = vplic_vcntxt_to_pcntxt(vcpu, vcntxt);
    struct plic_cntxt pcntxt;
    pcntxt.mode = PRIV_S;
    pcntxt.hart_id = cpu()->id;
    if(pcntxt.hart_id == cpu()->id) {
        int id = vplic_next_pending(vcpu, vcntxt);
        if(id != 0){
            //CSRS(CSR_HVIP, HIP_VSEIP);
            // if(id == 84) {
            //     printk("inject int 84\n");
            // }
            vcpu->regs.hvip |= HIP_VSEIP;
            fence_sync();
        } else  {
            //CSRC(CSR_HVIP, HIP_VSEIP);
            vcpu->regs.hvip &= ~(HIP_VSEIP);
            fence_sync();
        }
    } else {
        struct cpu_msg msg = {VPLIC_IPI_ID, UPDATE_HART_LINE, vcntxt};
        cpu_send_msg(pcntxt.hart_id, &msg);       
    }
}

static void vplic_ipi_handler(uint32_t event, uint64_t data) 
{
    switch(event) {
        case UPDATE_HART_LINE:
            vplic_update_hart_line(cpu()->vcpu, data);
            break;
    }
}

static void vplic_set_threshold(struct vcpu* vcpu, int vcntxt, uint32_t threshold) 
{
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    spin_lock(&vplic->lock);
    vplic->threshold[vcntxt] = threshold;
    //int pcntxt = vplic_vcntxt_to_pcntxt(vcpu, vcntxt);
    struct plic_cntxt pcntxt;
    pcntxt.mode = PRIV_S;
    pcntxt.hart_id = cpu()->id;
    int pcntxt_id = plic_plat_cntxt_to_id(pcntxt);
    plic_set_threshold(pcntxt_id, threshold);
    spin_unlock(&vplic->lock);

    vplic_update_hart_line(vcpu, vcntxt);
}

static void vplic_set_enbl(struct vcpu* vcpu, int vcntxt, irqid_t id, bool set)
{
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    spin_lock(&vplic->lock);
    if (id <= PLIC_MAX_INTERRUPTS && vplic_get_enbl(vcpu, vcntxt, id) != set) {
        if(set){
            //printk("set enable irq id = %d -------------------------------------------------------------------------------------------------------------------\n", id);
           
            bitmap_set(vplic->enbl[vcntxt],id);
        } else {
            bitmap_clear(vplic->enbl[vcntxt],id);
        }
        vcpuid_t target_vcpu_id = vcntxt / PLAT_PLIC_CNTXT_PER_HART;
        if(vcpu->vm->config->platform.is_cpu_static || vcpu->id == target_vcpu_id) {
            struct vcpu *target_vcpu = vm_get_vcpu(vcpu->vm, target_vcpu_id);
            if(!vcpu->vm->config->platform.is_cpu_static && vcpu->id != target_vcpu->id) {
                ERROR("set enable error!, cpuid = %d\n", cpu()->id);
            }
            if(vplic_get_hw(target_vcpu, id)){
                //int pcntxt_id = vplic_vcntxt_to_pcntxt(vcpu, vcntxt);
                struct plic_cntxt pcntxt;
                pcntxt.mode = PRIV_S;
                if(vcpu->vm->config->platform.is_cpu_static) {
                    pcntxt.hart_id = target_vcpu->phys_id;
                } else {
                    pcntxt.hart_id = cpu()->id;
                }
                int pcntxt_id = plic_plat_cntxt_to_id(pcntxt);
                plic_set_enbl(pcntxt_id, id, set);
            } else {
                //printk("222222222\n");
                //printk("cpu id = %d, curr vm_id = %d, vcpuid = %d, vmid = %d, vcpuid = %d, id = %d\n", cpu()->id, vcpu->vm->id, vcpu->id, target_vcpu->vm->id, target_vcpu->id, id);
                vplic_update_hart_line(target_vcpu, vcntxt);
            }
        }
    }
    spin_unlock(&vplic->lock);
}

static void vplic_set_prio(struct vcpu *vcpu, irqid_t id, uint32_t prio)
{
    struct vplic *vplic = &vcpu->vm->arch.vplic;
    spin_lock(&vplic->lock);
    if (id <= PLIC_MAX_INTERRUPTS && vplic_get_prio(vcpu, id) != prio) {
        vplic->prio[id] = prio;
        if(vplic_get_hw(vcpu,id)){
            plic_set_prio(id, prio);
        } else {
            for(size_t i = 0; i < vplic->cntxt_num; i++) {
                if(vplic_plat_id_to_vcntxt(i).mode != PRIV_S) continue;
                if(vplic_get_enbl(vcpu, i, id)) {
                    vplic_update_hart_line(vcpu, i);
                }
            }
        }
    }
    spin_unlock(&vplic->lock);
}

static irqid_t vplic_claim(struct vcpu *vcpu, int vcntxt)
{
    spin_lock(&vcpu->vm->arch.vplic.lock);
    irqid_t int_id = vplic_next_pending(vcpu, vcntxt);
    bitmap_clear(vcpu->vm->arch.vplic.pend, int_id);
    bitmap_set(vcpu->vm->arch.vplic.act, int_id);
    spin_unlock(&vcpu->vm->arch.vplic.lock);

    vplic_update_hart_line(vcpu, vcntxt);
    return int_id;
}

static void vplic_complete(struct vcpu *vcpu, int vcntxt, irqid_t int_id)
{
    if(vplic_get_hw(vcpu ,int_id)){
        plic_hart[cpu()->arch.plic_cntxt].complete = int_id;
    }

    spin_lock(&vcpu->vm->arch.vplic.lock);
    bitmap_clear(vcpu->vm->arch.vplic.act, int_id);
    spin_unlock(&vcpu->vm->arch.vplic.lock);

    vplic_update_hart_line(vcpu, vcntxt);
}

void vplic_inject(struct vcpu *vcpu, irqid_t id)
{
    struct vplic * vplic = &vcpu->vm->arch.vplic;
    spin_lock(&vplic->lock);
    // if(id == 47) {
    //     printk("vplic_inject 111\n");
    // }
    if (id > 0 && id <= PLIC_MAX_INTERRUPTS && !vplic_get_pend(vcpu, id)) {
        // if(id == 47) {
        //     printk("vplic_inject 222\n");
        // }
        bitmap_set(vplic->pend, id);
        if(vplic_get_hw(vcpu, id)) {
            // if(id == 47) {
            //     printk("vplic_inject 333\n");
            // }
            struct plic_cntxt vcntxt = {vcpu->id, PRIV_S};
            //todo hml
            int vcntxt_id = vplic_plat_vcntxt_to_id(vcntxt);
            // if(id != 18)
            // printk("vplic_inject vcntxt_id = %d, vm_id = %d, vcpu_id=%d, int id= %d\n", vcntxt_id,vcpu->vm->id, vcpu->id, id);
            // if(id == 18) {
            //     printk("vplic_inject444 vcntxt_id = %d, vcpu_id=%d\n", vcntxt_id, vcpu->id);
            //     struct plic_cntxt pcntxt;
            //     pcntxt.mode = PRIV_S;
            //     pcntxt.hart_id = cpu()->id;
            //     int pcntxt_id = plic_plat_cntxt_to_id(pcntxt);
            //     for (int i = 0; i < 5; i++) { 
            //         printk("vplic_inject enable i = %d, phys = %d, virt value = %d\n", i, plic_global->enbl[pcntxt_id][i], vplic->enbl[vcntxt_id][i]);
            //         //plic_global->enbl[pcntxt_id][i] = vplic->enbl[vcntxt_id][i];
            //     }
            // }
            vplic_update_hart_line(vcpu, vcntxt_id);
        } else {
            // if(id == 47) {
            //     printk("vplic_inject 555\n");
            // }
            for(size_t i = 0; i < vplic->cntxt_num; i++) {
                if(vplic_plat_id_to_vcntxt(i).mode != PRIV_S) continue;
                if(vplic_get_enbl(vcpu, i, id) && 
                vplic_get_prio(vcpu, id) > vplic_get_theshold(vcpu, i)) {
                    // if(id == 47) {
                    //     printk("vplic_inject 666\n");
                    // }
                    vplic_update_hart_line(vcpu, i);
                }
            }
        }
    }
    spin_unlock(&vplic->lock);
}

static void vplic_emul_prio_access(struct emul_access *acc)
{
    irqid_t int_id = (acc->addr & 0xfff) / 4;
    //printk(" vplic_emul_prio_access cpu_id = %d, int_id = %d, vm_id = %d\n", cpu()->id, int_id, cpu()->vcpu->vm->id);
    if (acc->write) {
        vplic_set_prio(cpu()->vcpu,int_id, vcpu_readreg(cpu()->vcpu, acc->reg));
    } else {
        vcpu_writereg(cpu()->vcpu, acc->reg, vplic_get_prio(cpu()->vcpu,int_id));
    }
}

static void vplic_emul_pend_access(struct emul_access *acc)
{
    // pend registers are read only
    if (acc->write) return;

    irqid_t first_int = ((acc->addr & 0xfff) / 4) * 32;

    uint32_t val = 0;
    for (size_t i = 0; i < 32; i++) {
        if (vplic_get_pend(cpu()->vcpu, first_int + i)) {
            val |= (1ULL << i);
        }
    }

    vcpu_writereg(cpu()->vcpu, acc->reg, val);
}

static void vplic_emul_enbl_access(struct emul_access *acc)
{
    //todo hml
    int vcntxt_id =
        (((acc->addr - 0x2000) & 0x1fffff) / 4) / PLIC_NUM_ENBL_REGS;
    irqid_t first_int = ((acc->addr & 0x7f) / 4) * 32;
    unsigned long val = acc->write ? vcpu_readreg(cpu()->vcpu, acc->reg) : 0;
    
    if(vplic_vcntxt_valid(cpu()->vcpu, vcntxt_id)) {
        for (size_t i = 0; i < 32; i++) {
            if (acc->write) {
                vplic_set_enbl(cpu()->vcpu, vcntxt_id, first_int + i, val & (1U << i));
            } else {
                val |= (vplic_get_enbl(cpu()->vcpu, vcntxt_id, first_int + i) ? (1U << i)
                                                                : 0);
            }
        }
    }

    if (!acc->write) {
        vcpu_writereg(cpu()->vcpu, acc->reg, val);
    }
}

static bool vplic_global_emul_handler(struct emul_access *acc)
{
    // only allow aligned word accesses
    if (acc->width != 4 || acc->addr & 0x3) return false;

    switch ((acc->addr >> 12) & 0x3) {
        case 0:
            vplic_emul_prio_access(acc);
            break;
        case 1:
            vplic_emul_pend_access(acc);
            break;
        default:
            vplic_emul_enbl_access(acc);
            break;
    }

    return true;
}

static bool vplic_hart_emul_handler(struct emul_access *acc)
{
    // only allow aligned word accesses
    if (acc->width > 4 || acc->addr & 0x3) return false;

    int vcntxt = ((acc->addr - PLIC_CLAIMCMPLT_OFF) >> 12) & 0x3ff;
    if(!vplic_vcntxt_valid(cpu()->vcpu, vcntxt)) {
        if(!acc->write) {
            vcpu_writereg(cpu()->vcpu, acc->reg, 0);
        }
        return true;
    }

    switch (acc->addr & 0xf) {
        case offsetof(struct plic_hart_hw, threshold):
            if (acc->write) {
                vplic_set_threshold(cpu()->vcpu, vcntxt, vcpu_readreg(cpu()->vcpu, acc->reg));
            } else {
                vcpu_writereg(cpu()->vcpu, acc->reg, vplic_get_theshold(cpu()->vcpu, vcntxt));
            }
            break;
        case offsetof(struct plic_hart_hw, claim):
            if (acc->write) {
                vplic_complete(cpu()->vcpu, vcntxt, vcpu_readreg(cpu()->vcpu, acc->reg));
            } else {
                vcpu_writereg(cpu()->vcpu, acc->reg, vplic_claim(cpu()->vcpu, vcntxt));
            }
            break;
    }

    return true;
}

void vplic_init(struct vm *vm, vaddr_t vplic_base)
{
   if (cpu()->id == vm->master) {
        //printk("vm_id = %d vplic init\n", vm->id);
        vm->arch.vplic.plic_global_emul = (struct emul_mem) {
            .va_base = vplic_base,
            .size = sizeof(struct plic_global_hw),
            .handler = vplic_global_emul_handler
        };

        vm_emul_add_mem(vm, &vm->arch.vplic.plic_global_emul);

        vm->arch.vplic.plic_claimcomplte_emul = (struct emul_mem) {
            .va_base = vplic_base + PLIC_CLAIMCMPLT_OFF,
            .size = sizeof(struct plic_hart_hw) * vm->cpu_num * PLAT_PLIC_CNTXT_PER_HART,
            .handler = vplic_hart_emul_handler
        };

        vm_emul_add_mem(vm, &vm->arch.vplic.plic_claimcomplte_emul);

        /* assumes 2 contexts per hart */
        vm->arch.vplic.cntxt_num = vm->cpu_num * PLAT_PLIC_CNTXT_PER_HART; 
    }
}


// 恢复新VCPU的PLIC状态
void vplic_restore(struct vcpu *vcpu)
{
    volatile struct plic_hart_hw *plic_hart_hw = &plic_hart[cpu()->arch.plic_cntxt];
    struct vplic *vplic = &(vcpu->vm->arch.vplic);
    int vcntxt_id = (vcpu->id * PLAT_PLIC_CNTXT_PER_HART) + 1;
    struct plic_cntxt pcntxt;
    pcntxt.mode = PRIV_S;
    pcntxt.hart_id = cpu()->id;
    int pcntxt_id = plic_plat_cntxt_to_id(pcntxt);
   
    spin_lock(&vplic->lock);
    
    // 先禁用所有中断，避免在恢复过程中误触发
    //plic_hart->threshold = PLIC_MAX_PRIORITY;

    // 清除当前物理PLIC的使能状态
    for (int i = 0; i < 5; i++) {
        plic_global->enbl[pcntxt_id][i] = 0;
    }
    // 恢复prio寄存器
   for (size_t i = 1; i <= PLIC_IMPL_INTERRUPTS; i++) {
        //printk("restore prio i = %d, before value = %d, after value = %d\n", i, plic_global->prio[i], vplic->prio[i]);
        plic_global->prio[i] = vplic->prio[i];
    }

    // 恢复阈值寄存器
    plic_hart_hw->threshold = vplic->threshold[vcntxt_id];
 
    // 恢复中断使能状态
    for (int i = 0; i < 5; i++) { 
        //printk("restore enable vcpu_id = %d, pcntxt_id = %d, vcntxt_id = %d, i = %d,  pyhs value= %d, after value = %d\n", vcpu->id, pcntxt_id, vcntxt_id, i, plic_global->enbl[pcntxt_id][i], vplic->enbl[vcntxt_id][i]);
        plic_global->enbl[pcntxt_id][i] = vplic->enbl[vcntxt_id][i];
    }

    spin_unlock(&vplic->lock);
}

/**
 * SPDX-License-Identifier: Apache-2.0 
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

#include <vm.h>
#include <page_table.h>
#include <arch/csrs.h>
#include <arch/vplic.h>
#include <arch/instructions.h>
#include <string.h>
#include <config.h>

void vm_arch_init(struct vm *vm, const struct vm_config *config)
{
    paddr_t root_pt_pa;
    mem_translate(&cpu()->as, (vaddr_t)vm->as.pt.root, &root_pt_pa);
    //printk("root_pt_pa:%x\n\r", root_pt_pa);
    unsigned long hgatp = (root_pt_pa >> PAGE_SHIFT) | (HGATP_MODE_DFLT) |
                          ((vm->id << HGATP_VMID_OFF) & HGATP_VMID_MSK);
    //printk("vm->id = %d", vm->id);
    CSRW(CSR_HGATP, hgatp);
    //printk("hgatp = %x\n\r", hgatp);
    //printk("vm root_pt_pa = %x\n\r", root_pt_pa);
    //vplic_init(vm, platform.arch.plic_base);
}

void vcpu_arch_init(struct vcpu *vcpu, struct vm *vm) {
    vcpu->arch.sbi_ctx.lock = SPINLOCK_INITVAL;
    vcpu->arch.sbi_ctx.state = vcpu->id == 0 ?  STARTED : STOPPED;
    //vcpu->arch.sbi_ctx.state = STARTED;
}
void vcpu_arch_reset(struct vcpu *vcpu, vaddr_t entry)
{
    memset(&vcpu->regs, 0, sizeof(struct arch_regs));
    
    //CSRW(sscratch, &vcpu->regs);

    vcpu->regs.hstatus = HSTATUS_SPV | HSTATUS_VSXL_64;
    vcpu->regs.sstatus = SSTATUS_SPP_BIT | SSTATUS_FS_DIRTY | SSTATUS_XS_DIRTY;
    //printk("vm_id:%d, vcpu_id:%d, entry:%lx\n\r", vcpu->vm->id, vcpu->id, entry);
    vcpu->regs.sepc = entry;
    vcpu->regs.a0 = vcpu->arch.hart_id = vcpu->id;
    vcpu->regs.a1 = 0;  // according to sbi it should be the dtb load address

    vcpu->regs.vsstatus = SSTATUS_SD | SSTATUS_FS_DIRTY | SSTATUS_XS_DIRTY;
    paddr_t root_pt_pa;
    mem_translate(&cpu()->as, (vaddr_t)vcpu->vm->as.pt.root, &root_pt_pa);
    //printk("root_pt_pa:%x\n\r", root_pt_pa);
    unsigned long hgatp = (root_pt_pa >> PAGE_SHIFT) | (HGATP_MODE_DFLT) |
                          ((vcpu->vm->id << HGATP_VMID_OFF) & HGATP_VMID_MSK);
    //CSRW(CSR_HGATP, hgatp);
    vcpu->regs.hgatp = hgatp;
    //printk("VM_ID = %d, hgatp = %x\n\r",vcpu->vm->id,  hgatp);

    //CSRW(CSR_HCOUNTEREN, HCOUNTEREN_TM);
    //CSRW(CSR_HTIMEDELTA, 0);
    // CSRW(CSR_VSSTATUS, SSTATUS_SD | SSTATUS_FS_DIRTY | SSTATUS_XS_DIRTY);
    //CSRW(CSR_HIE, 0);
    // CSRW(CSR_VSTVEC, 0);
    // CSRW(CSR_VSSCRATCH, 0);
    // CSRW(CSR_VSEPC, 0);
    // CSRW(CSR_VSCAUSE, 0);
    // CSRW(CSR_VSTVAL, 0);
    //CSRW(CSR_HVIP, 0);
    // CSRW(CSR_VSATP, 0);
}
// void vcpu_restore_csr(struct vcpu* vcpu) {
//     printk("1\n\r");
//     CSRW(CSR_VSSTATUS, vcpu->vsstatus);
//     CSRW(CSR_VSIE, vcpu->vsie);
//     CSRW(CSR_VSTVEC, vcpu->vstvec);
//     CSRW(CSR_VSSCRATCH, vcpu->vsscratch);
//     CSRW(CSR_VSEPC, vcpu->vsepc);
//     CSRW(CSR_VSCAUSE, vcpu->vscause);
//     CSRW(CSR_VSTVAL, vcpu->vstval);
//     CSRW(CSR_VSIP, vcpu->vsip);
//     CSRW(CSR_VSATP, vcpu->vsatp);
//     printk("2\n\r");
//     // CSRW(CSR_HSTATUS, vcpu->hstatus);
//     // CSRW(CSR_HEDELEG, vcpu->hedeleg);
//     // CSRW(CSR_HIDELEG, vcpu->hideleg);
//     // CSRW(CSR_HIE, vcpu->hie);
//     // CSRW(CSR_HTIMEDELTA, vcpu->htimedelta);
//     // CSRW(CSR_HTIMEDELTAH, vcpu->htimedeltah);
//     // CSRW(CSR_HCOUNTEREN, vcpu->hcounteren);
//     // CSRW(CSR_HGEIE, vcpu->hgeie);
//     // CSRW(CSR_HTVAL, vcpu->htval);
//     // CSRW(CSR_HIP, vcpu->hip);
//     // CSRW(CSR_HVIP, vcpu->hvip);
//     // CSRW(CSR_HTINST, vcpu->htinst);
//     // CSRW(CSR_HGATP, vcpu->hgatp);
//     // CSRW(CSR_HGEIP, vcpu->hgeip);
//      printk("3\n\r");
// }
// void vcpu_store_csr(struct vcpu* vcpu) {
//     vcpu->vsstatus = CSRR(CSR_VSSTATUS);
//     printk("vcpu->vsstatus = %lx\n\r", vcpu->vsstatus);
//     vcpu->vsie = CSRR(CSR_VSIE);
//     printk("vcpu->vsie = %lx\n\r", vcpu->vsie);
//     vcpu->vstvec = CSRR(CSR_VSTVEC);
//     printk("vcpu->vstvec = %lx\n\r", vcpu->vstvec);
//     vcpu->vsscratch = CSRR(CSR_VSSCRATCH);
//     printk("vcpu->vsscratch = %lx\n\r", vcpu->vsscratch);
//     vcpu->vsepc = CSRR(CSR_VSEPC);
//     printk("vcpu->vsepc = %lx\n\r", vcpu->vsepc);
//     vcpu->vscause = CSRR(CSR_VSCAUSE);
//     printk("vcpu->vscause = %lx\n\r", vcpu->vscause);
//     vcpu->vstval = CSRR(CSR_VSTVAL);
//     printk("vcpu->vstval = %lx\n\r", vcpu->vstval);
//     vcpu->vsip = CSRR(CSR_VSIP);
//     printk("vcpu->vsip = %lx\n\r", vcpu->vsip);
//     vcpu->vsatp = CSRR(CSR_VSATP); 
//     printk("vcpu->vsatp = %lx\n\r", vcpu->vsatp);
//     // vcpu->hstatus = CSRR(CSR_HSTATUS);
//     // vcpu->hedeleg = CSRR(CSR_HEDELEG);
//     // vcpu->hideleg = CSRR(CSR_HIDELEG);
//     // vcpu->hie = CSRR(CSR_HIE);
//     // vcpu->htimedelta = CSRR(CSR_HTIMEDELTA);
//     // vcpu->htimedeltah = CSRR(CSR_HTIMEDELTAH);
//     // vcpu->hcounteren = CSRR(CSR_HCOUNTEREN);
//     // vcpu->hgeie = CSRR(CSR_HGEIE);
//     // vcpu->htval = CSRR(CSR_HTVAL);
//     // vcpu->hip = CSRR(CSR_HIP);
//     // vcpu->hvip = CSRR(CSR_HVIP);
//     // vcpu->htinst = CSRR(CSR_HTINST);
//     // vcpu->hgatp = CSRR(CSR_HGATP);
//     // vcpu->hgeip = CSRR(CSR_HGEIP);
// }
unsigned long vcpu_readreg(struct vcpu *vcpu, unsigned long reg)
{
    if ((reg <= 0) || (reg > 31)) return 0;
    return vcpu->regs.x[reg - 1];
}

void vcpu_writereg(struct vcpu *vcpu, unsigned long reg, unsigned long val)
{
    if ((reg <= 0) || (reg > 31)) return;
    vcpu->regs.x[reg - 1] = val;
}

unsigned long vcpu_readpc(struct vcpu *vcpu)
{
    return vcpu->regs.sepc;
}

void vcpu_writepc(struct vcpu *vcpu, unsigned long pc)
{
    vcpu->regs.sepc = pc;
}

void vcpu_arch_run(struct vcpu *vcpu){
    if(vcpu->arch.sbi_ctx.state == STARTED){
        printk("vm_id:%d vcpu_id:%d cpu_id = %d vcpu_arch_entry........ entry address = %lx\n\r", vcpu->vm->id, vcpu->id, cpu()->id, vcpu->regs.sepc);
        cpu()->vcpu->regs.time = CSRR(CSR_TIME);
        vcpu_arch_entry();
    } else {
        //printk("vm_id:%d vcpu_id:%d  cpu id = %d cpu idle........\n\r",  vcpu->vm->id, vcpu->id, cpu()->id);
        cpu_idle();
    }    

}

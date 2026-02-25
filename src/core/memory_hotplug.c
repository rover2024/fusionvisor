
 #include <memory_hotplug.h>

 #include <cpu.h>
 #include <vmm.h>
 #include <hypercall.h>
 #include <config.h>
 #include <vm.h>
 #include <mem.h>
 
 
 
 unsigned long memory_hotplug_hypercall(unsigned long arg0) {
    unsigned long ret = 2;
    struct vm *vm = cpu()->vcpu->vm;
    struct vm_platform *platform =  &vm->config->platform;
    struct vm_mem_region *regs = platform->regions;
    for (int i = 0; i < platform->region_num; i++)
    {
        struct vm_mem_region *reg = &regs[i];
        //printk("memory_hotplug_hypercall loop arg0 = %d, reg->is_dynamic = %d, reg->status = %d\n", arg0,  reg->is_dynamic, reg->status);
        if(reg->status == REMAINING && reg->is_dynamic == arg0) {
            if(arg0 == 0) {//static allocate
                //printk("static alloc\n");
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
            
                vaddr_t va = mem_alloc_map(&vm->as, SEC_VM_ANY, pa_ptr,
                            (vaddr_t)reg->base, n, PTE_VM_FLAGS);
                if (va != (vaddr_t)reg->base) {
                    ret = -HC_E_FAILURE;
                    reg->status = REMAINING;
                    printk("static alloc fail\n");
                } else {
                    vm->mem_allocated_size += reg->size;
                    reg->status = ALLOCATED;
                    ret = 0;
                    paddr_t pa;
                    bool success = mem_translate(&vm->as, reg->base, &pa);
                    if (success) {
                        printk("transtale success pa = %lx\n", pa);
                    } else {
                        printk("transtale fail\n");
                    }
                    //printk("static alloc success\n");
                }
            } else {//dynamic allocate
                //printk("memory hotplug reg is dynamic, add_mem, reg->base = %lx, reg->size = %lx\n", reg->base, reg->size);
                reg->dynamic_mem_emul = (struct emul_mem) {
                    .va_base = reg->base,
                    .size = reg->size,
                    .handler = vm_dynamic_mem_emul_handler
                };
                vm_emul_add_mem(vm, &reg->dynamic_mem_emul);
                ret = 0;
            }
            if(ret == 0) vm->mem_size += reg->size;
            break;
        }
    }
    //printk("memory_hotplug_hypercall ret = %d\n", ret);
    return ret;
 }

 unsigned long memory_hotplug_guest_fail_hypercall(unsigned long arg0, unsigned long arg1) {
    unsigned long ret = -HC_E_FAILURE;
    struct vm *vm = cpu()->vcpu->vm;
    struct vm_platform *platform =  &vm->config->platform;
    struct vm_mem_region *regs = platform->regions;
    for (int i = 0; i < platform->region_num; i++)
    {
        struct vm_mem_region *reg = &regs[i];
        printk("fial memory_hotplug_hypercall loop arg0 = %d, reg->is_dynamic = %d, reg->status = %d\n", arg0,  reg->is_dynamic, reg->status);
        if(reg->status == ALLOCATED && reg->is_dynamic == arg0 && arg1 == reg->base) {
            reg->status = REMAINING;
            ret = -HC_E_SUCCESS;
            if(arg0 == 0) {//static allocate
                printk("memory hotplug statict remove\n");
                size_t n = NUM_PAGES(reg->size);
                mem_unmap(&vm->as, reg->base, n, true);
            } else {//dynamic allocate
                printk("memory hotplug reg is dynamic, remove\n");
                vm_emul_remove_mem(vm, reg->base);
            }
        }
    }
    printk("memory_hotplug_hypercall remove ret = %d\n", ret);
    return ret;
 }
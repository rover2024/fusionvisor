#include <scheduler_algo_fifo.h>
#include <list.h>
#include <scheduler.h>

void scheduler_init(struct scheduler* scheduler) {
    struct list* list = NULL;
    size_t size = sizeof(struct list);
    size = ALIGN(size, PAGE_SIZE);
    list = mem_alloc_page(NUM_PAGES(size), SEC_HYP_GLOBAL, false);
    if(list == NULL) {
        ERROR("alloc fifo list fail\n");
    }
    list_init(list);
    scheduler->vcpus = list;
    if(scheduler->priority == SCHED_HIGH_PRIORITY) {
        int *tmp = NULL;
        size = ALIGN(scheduler->window_size * 4, PAGE_SIZE);
        tmp = mem_alloc_page(NUM_PAGES(size), SEC_HYP_GLOBAL, false);
        if(tmp == NULL) {
            ERROR("alloc scheduler->window_results fail\n");
        }
        scheduler->window_results = tmp;
    }
}
void add_vcpu(void* vcpus, struct vcpu* vcpu) {
    struct list* idle_vcpus = (struct list*)vcpus;
    list_push(idle_vcpus, (node_t *)vcpu);
    //printk("cpu id = %d, add vm_id = %d vcpu id = %d\n", cpu()->id, vcpu->vm->id, vcpu->id);
}

struct vcpu* schedule_vcpu(void* vcpus) {
    struct list* idle_vcpus = (struct list*)vcpus;
    if(list_empty(idle_vcpus)) {
        //printk("list is null\n\r");
        return NULL;
    }
    //return (struct vcpu*)list_pop(&scheduler.idle_vcpus);
    while(true) {
        struct vcpu* vcpu = (struct vcpu*)list_pop(idle_vcpus);
        //printk("pop vm_id = %d\n", vcpu->vm->id);
        if(vcpu == NULL) return NULL;
        if(!vcpu->active && vcpu->int_count == 0) {
            spin_lock(&vcpu->active_lock);
            if(!vcpu->active && vcpu->int_count == 0) {
                vcpu->active = true;
                spin_unlock(&vcpu->active_lock);
                //printk("cpu id = %d, get vm_id = %d vcpu id = %d\n", cpu()->id, vcpu->vm->id, vcpu->id);
                return vcpu;
            }else {
                printk("discard vm_id = %d vcpu\n", vcpu->vm->id);
                list_push(idle_vcpus, &vcpu->node);
            }
            spin_unlock(&vcpu->active_lock);
        } else {
            printk("discard2 vm_id = %d vcpu\n", vcpu->vm->id);
        }
    }
}

struct scheduler_done fifo_done = {
    .init = scheduler_init,
    .add_vcpu = add_vcpu,
    .schedule_vcpu = schedule_vcpu
};

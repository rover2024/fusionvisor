#include <scheduler.h>
#include <vm.h>
#include <config.h>
#include <scheduler_algo_fifo.h>
#include <arch/csrs.h>
#include <fences.h>
#include <vmm.h>

unsigned long static_start_time = 0;
unsigned long linux_start_time = 0;

unsigned long dynamic_start_time = 0;
unsigned long dynamic_end_time = 0;

void schedulers_init() {
   
    for(int i = 0; i < config.scheduler_num; i++) {
        struct scheduler* scheduler = &config.schedulers[i];
        switch (scheduler->algo)
        {
            case SCHED_ALGO_FIFO:
                scheduler->done = &fifo_done;
                break;
            default:
                scheduler->done = &fifo_done;
                break;
        }
        scheduler->vcpu_count = 0;
        scheduler->done->init(scheduler);
        if(scheduler->vcpus == NULL) {
            ERROR("scheduler->vcpu is NULL\n");
        }
    }

    for(int i = 0; i < config.scheduler_num; i++) {
        struct scheduler* scheduler = &config.schedulers[i];
        spin_lock(&scheduler->lock);
        if(scheduler->curr_cpu_num < scheduler->boot_cpu_num) {
            cpu()->scheduler = scheduler;
            printk("cpu id = %d  get scheduler -----------------------\n", cpu()->id);
            scheduler->cpus |= (1UL << cpu()->id);
            scheduler->curr_cpu_num++;
            spin_unlock(&scheduler->lock);
            break;
        }
        spin_unlock(&scheduler->lock);
    }
}

void scheduler_alloc() {
    if(cpu()->scheduler != NULL) {
        return;
    }
    for(int i = 0; i < config.scheduler_num; i++) {
        struct scheduler* scheduler = &config.schedulers[i];
        spin_lock(&scheduler->lock);
        if(scheduler->curr_cpu_num < scheduler->boot_cpu_num) {
            cpu()->scheduler = scheduler;
            printk("cpu id = %d  get scheduler -----------------------\n", cpu()->id);
            scheduler->cpus |= (1UL << cpu()->id);
            scheduler->curr_cpu_num++;
            spin_unlock(&scheduler->lock);
            break;
        }
        spin_unlock(&scheduler->lock);
    }
}

struct scheduler* get_priority_scheduler(int priority) {
    for(int i = 0; i < config.scheduler_num; i++) {
        struct scheduler* scheduler = &config.schedulers[i];
        if(scheduler->priority == priority) {
            return scheduler;
        }
    }
    return NULL;
}
void scheduler_msg_handler(uint32_t event, uint64_t data);
CPU_MSG_HANDLER(scheduler_msg_handler, SCHEDULER_MSG_ID);

void scheduler_msg_handler(uint32_t event, uint64_t data)
{
    union scheduler_msg_data scheduler_msg_data = { .raw = data };
    switch (event) {
        case REALLOCATE_CPU_DYNAMIC:
            cpu()->scheduler->cpus &= ~(1UL << cpu()->id);
            cpu()->scheduler->curr_cpu_num--;
            cpu()->scheduler->status = NORMAL;
            struct scheduler* high_priority_scheduler  = get_priority_scheduler(SCHED_HIGH_PRIORITY);
            high_priority_scheduler->cpus |= (1UL << cpu()->id);
            high_priority_scheduler->curr_cpu_num++;
            high_priority_scheduler->total_upset_count = 0;
            high_priority_scheduler->total_good_count = 0;
            high_priority_scheduler->window_index = 0;
            high_priority_scheduler->window_filled = false;

            cpu()->vcpu->active = false;
            cpu()->vcpu->vm->cpus &= ~(1UL << cpu()->id);
            cpu()->scheduler->done->add_vcpu(cpu()->scheduler->vcpus, cpu()->vcpu);
            
            struct vcpu* vcpu = high_priority_scheduler->done->schedule_vcpu(high_priority_scheduler->vcpus);
            vcpu->phys_id = cpu()->id;
            cpu()->vcpu = vcpu;
            cpu()->scheduler = high_priority_scheduler;

            struct vm* vm = vcpu->vm;
            vm->cpus |= (1UL << cpu()->id);
        
            CSRW(sscratch, &vcpu->regs);
            cpu()->vcpu->regs.hvip |= HIP_VSTIP;
            //CSRC(sie, SIE_STIE);
            high_priority_scheduler->status = NORMAL;
            vplic_restore(cpu()->vcpu);
            dynamic_end_time = CSRR(CSR_TIME);
            fence_sync_write();
            printk("reallocate cpu finishi\n");
            //printk("dynamic ok, start_time = %lu, end_time = %lu, cost time = %lu\n",dynamic_start_time,dynamic_end_time, dynamic_end_time - dynamic_start_time);
            break;
        case REALLOCATE_CPU_STATIC:
            printk("cpu_id= %d receive reallocate static request vm_id = %d, vcpu_id = %d, cpu_id = %d \n", cpu()->id, scheduler_msg_data.vm_id, scheduler_msg_data.vcpu_id, scheduler_msg_data.cpu_id);
            spin_lock(&cpu()->scheduler->lock);
            cpu()->scheduler->cpus &= ~(1UL << cpu()->id);
            cpu()->scheduler->curr_cpu_num--;
            cpu()->scheduler->status = NORMAL;
            cpu()->vcpu->active = false;
            cpu()->vcpu->vm->cpus &= ~(1UL << cpu()->id);
            cpu()->scheduler->done->add_vcpu(cpu()->scheduler->vcpus, cpu()->vcpu);
            spin_unlock(&cpu()->scheduler->lock);
            cpu()->scheduler = NULL;
            
            struct vm* target_vm = get_vm_by_id(scheduler_msg_data.vm_id);
            struct vcpu* target_vcpu = vm_get_vcpu(target_vm, scheduler_msg_data.vcpu_id);


            target_vcpu->phys_id = cpu()->id;
            cpu()->vcpu = target_vcpu;



            struct cpu_msg msg = {
                .handler = SCHEDULER_MSG_ID,
                .event = REALLOCATE_ACK,
            };
            //printk("cpu_id= %d reallocate_ack cpu_send_msg\n", cpu()->id);
            cpu_send_msg(scheduler_msg_data.cpu_id, &msg);
            //printk("cpu_id= %d ready to idle\n", cpu()->id);
            CSRC(sie, SIE_STIE);
            CSRC(sip, SIP_SSIP);
            cpu_arch_idle();
            break;
        case REALLOCATE_ACK:
            printk("cpu_id= %d inject irq\n", cpu()->id);
            ;
            struct vm* vm1 = cpu()->vcpu->vm;
            vm1->reallocate_status = NORMAL;
            vm1->window_filled = false;
            vm1->window_index = 0;
            vm1->total_upset_count = 0;
            linux_start_time = CSRR(CSR_TIME);
            vcpu_inject_hw_irq(cpu()->vcpu, 46);
            break;
        default:
            WARNING("unknown scheduler msg");
            break;
    }
}


void send_reallocate_msg_dynamic(struct scheduler* curr_scheduler, struct scheduler* target_scheduler) {
    printk("cpu_id = %d, ready to send reallocate msg-------------------------------------\n", cpu()->id);
    dynamic_start_time = CSRR(CSR_TIME);
    struct cpu_msg msg = {
        .handler = SCHEDULER_MSG_ID,
        .event = REALLOCATE_CPU_DYNAMIC,
    };
    for(int i = 0; i < PLAT_CPU_NUM; i++) {
        cpuid_t hartid = platform.cpuids[i];
        if((1UL << hartid) & target_scheduler->cpus) {
            curr_scheduler->status = REALLOCATING;
            target_scheduler->status = REALLOCATING;
            cpu_send_msg(hartid, &msg);
            return;
        }
    }
}

void send_reallocate_msg_static(struct scheduler* target_scheduler) {
    printk("cpu_id = %d, ready to send_reallocate_msg_static\n", cpu()->id);
    static_start_time = CSRR(CSR_TIME);
    union scheduler_msg_data data = {
        .vm_id = cpu()->vcpu->vm->id,
        .vcpu_id = cpu()->vcpu->vm->pcpu_num,
        .cpu_id = cpu()->id,
    };
    //printk("send_reallocate_msg_static vm_id = %d, vcpu_id = %d, cpu_id = %d\n", data.vm_id, data.vcpu_id, data.cpu_id);
    struct cpu_msg msg = {
        .handler = SCHEDULER_MSG_ID,
        .event = REALLOCATE_CPU_STATIC,
        .data = data.raw,
    };
    for(int i = 0; i < PLAT_CPU_NUM; i++) {
        cpuid_t hartid = platform.cpuids[i];
        if((1UL << hartid) & target_scheduler->cpus) {
            cpu()->vcpu->vm->reallocate_status = REALLOCATING;
            target_scheduler->status = REALLOCATING;
            //printk("cpu_id = %d, send_reallocate_msg_static cpu_send_msg\n", cpu()->id);
            cpu_send_msg(hartid, &msg);
            return;
        }
    }
}



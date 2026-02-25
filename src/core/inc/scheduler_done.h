
#ifndef __SCHEDULER_DONE_H__
#define __SCHEDULER_DONE_H__

#include <fusionvisor.h>
#include <vm.h>

struct scheduler;
struct scheduler_done {
  void (*init)(struct scheduler* scheduler);
  void (*add_vcpu)(void* vcpus, struct vcpu* vcpu);
  struct vcpu* (*schedule_vcpu)(void* vcpus);
};

#endif /* __SCHEDULER_DONE_H__ */

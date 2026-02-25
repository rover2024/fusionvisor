
#ifndef MEMORY_HOTPLUG_H
#define MEMORY_HOTPLUG_H

#include <fusionvisor.h>
#include <mem.h>

unsigned long memory_hotplug_hypercall(unsigned long arg0);
unsigned long memory_hotplug_guest_fail_hypercall(unsigned long arg0, unsigned long arg1);
#endif /* MEMORY_HOTPLUG_H */

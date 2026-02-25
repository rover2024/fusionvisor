## SPDX-License-Identifier: Apache-2.0
## Copyright (c) FusionVisorProject and Contributors. All rights reserved.

core-objs-y+=init.o
core-objs-y+=mem.o
core-objs-y+=cache.o
core-objs-y+=interrupts.o
core-objs-y+=cpu.o
core-objs-y+=vmm.o
core-objs-y+=vm.o
core-objs-y+=config.o
core-objs-y+=console.o
core-objs-y+=objpool.o
core-objs-y+=hypercall.o
core-objs-y+=scheduler.o
core-objs-y+=scheduler_algo_fifo.o
core-objs-y+=memory_hotplug.o
core-objs-y+=dynamic_rr.o
core-objs-y+=virtio_gpio.o
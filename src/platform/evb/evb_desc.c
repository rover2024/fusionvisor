/**
 * SPDX-License-Identifier: Apache-2.0 
 * Copyright (c) FusionVisor Project and Contributors. All rights reserved.
 */

 #include <platform.h>

 struct platform platform = {
 
     .cpu_num = 8,
     //todo hml
     .cpuids = {0,1,2,3,16,17,18,19},
     .freq_hz = 10000000,
     .region_num = 1,
     .regions =  (struct mem_region[]) {
         {
            .base = 0x80200000,
            .size = 0x300000000 - 0x200000
         }
     },
 
     .arch = {
         .plic_base = 0x9000000,
     }
 
 };
 
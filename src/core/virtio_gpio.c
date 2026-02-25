#include <virtio_gpio.h>
#include <spinlock.h>
#include <vm.h>
#include <config.h>
#include <mem.h>
#include <arch/fences.h>
#include <string.h>

spinlock_t read_lock = SPINLOCK_INITVAL;
spinlock_t write_lock = SPINLOCK_INITVAL;
uint32_t get_gpio_direction(struct virtio_gpio *virtio_gpio, uint16_t gpio) {
    printk("for vline:%d, line:%d get_gpio_direction value:%d\n\r", gpio, virtio_gpio->vlines[gpio].offset, virtio_gpio->vlines[gpio].dir);
    return virtio_gpio->vlines[gpio].dir;
}
void set_gpio_direction(struct virtio_gpio *virtio_gpio, uint16_t gpio, uint32_t value) {
    printk("for vline:%d, line:%d set_gpio_direction value:%d\n\r", gpio,virtio_gpio->vlines[gpio].offset, value);
    virtio_gpio->vlines[gpio].dir = value;
}

uint32_t get_gpio_value(struct virtio_gpio *virtio_gpio, uint16_t gpio) {
    printk("for vline:%d, line:%d get_gpio_value value:%d\n\r", gpio, virtio_gpio->vlines[gpio].offset, virtio_gpio->vlines[gpio].value);
    return virtio_gpio->vlines[gpio].value;
}
void set_gpio_value(struct virtio_gpio *virtio_gpio, uint16_t gpio, uint32_t value) {
    printk("for vline:%d, line:%d set_gpio_value value:%d\n\r", gpio, virtio_gpio->vlines[gpio].offset, value);
    virtio_gpio->vlines[gpio].value = value;
}

void virtio_gpio_req_handler(struct virtio_gpio *virtio_gpio) {
    struct virtq *vq = &virtio_gpio->requestq.vq;
   
    // 循环处理 avail 队列中的所有请求
    for (uint16_t last_avail_idx = virtio_gpio->requestq.last_avail_idx; last_avail_idx != vq->avail->idx;
                                                         last_avail_idx = (last_avail_idx+1) % (vq->num)) {
        printk("last_avail_idx %u\n\r", last_avail_idx);
        printk("vq->avail->idx %u\n\r", vq->avail->idx);
        printk("vq->used->idx %u\n\r", vq->used->idx);
        printk("vq->num %lu\n\r", vq->num );
        //printk("virtio gpio hander loop\n\r");
        // 获取当前请求的索引
        uint16_t req_idx = vq->avail->ring[last_avail_idx];
        printk("req_idx %lu\n\r", req_idx);

        // 获取请求描述符
        // not handle the desc field: flags,next seem to not neccessary
        struct virtq_desc *req_desc = &vq->desc[req_idx];
        printk("req_desc addr:%d\n\r", req_desc->addr);
        printk("req_desc flags:%d\n\r", req_desc->flags);
        printk("req_desc len:%d\n\r", req_desc->len);
        printk("req_desc next:%d\n\r", req_desc->next);
        struct virtio_gpio_request *request = (struct virtio_gpio_request *)(req_desc->addr);
        uint16_t res_idx = req_desc->next;
        struct virtq_desc *res_desc = &vq->desc[res_idx];
        printk("res_desc addr:%d\n\r", res_desc->addr);
        printk("res_desc flags:%d\n\r", res_desc->flags);
        printk("res_desc len:%d\n\r", res_desc->len);
        printk("res_desc next:%d\n\r", res_desc->next);

        //alloc virtio_gpio_response memory and alloc virt_desc
        struct virtio_gpio_response *response = (struct virtio_gpio_response *) (res_desc->addr);
        // 根据请求类型处理请求并准备响应
        switch (request->type) {
            //case VIRTIO_GPIO_MSG_GET_LINE_NAMES:
                // 假设没有实现获取 GPIO 引脚名称的逻辑
                //response->status = VIRTIO_GPIO_STATUS_OK;
                //break;

            case VIRTIO_GPIO_MSG_GET_DIRECTION:
                // 获取 GPIO 引脚的方向
                response->value = get_gpio_direction(virtio_gpio, request->gpio);
                response->status = VIRTIO_GPIO_STATUS_OK;
                break;

            case VIRTIO_GPIO_MSG_SET_DIRECTION:
                // 设置 GPIO 引脚的方向
                set_gpio_direction(virtio_gpio, request->gpio, request->value);
                response->status = VIRTIO_GPIO_STATUS_OK;
                break;

            case VIRTIO_GPIO_MSG_GET_VALUE:
                // 获取 GPIO 引脚的值
                response->value = get_gpio_value(virtio_gpio, request->gpio);
                printk("response value:%d\n\r", response->value);
                response->status = VIRTIO_GPIO_STATUS_OK;
                break;

            case VIRTIO_GPIO_MSG_SET_VALUE:
                // 设置 GPIO 引脚的值
                set_gpio_value(virtio_gpio, request->gpio, request->value);
                response->status = VIRTIO_GPIO_STATUS_OK;
                break;

            //case VIRTIO_GPIO_MSG_SET_IRQ_TYPE:
                // 设置 GPIO 引脚的中断类型
                //SetGpioIrqType(request->gpio, request->value);
                //response->status = VIRTIO_GPIO_STATUS_OK;
                //break;

            default:
                // 不支持的请求类型，设置错误状态
                response->status = VIRTIO_GPIO_STATUS_ERR;
                break;
        }

        // 将响应都放入 used 队列

        //notice! not res_idx but req_idx!!!
        vq->used->ring[vq->used->idx].id = req_idx;
        vq->used->ring[vq->used->idx].len = sizeof(struct virtio_gpio_response);
        printk("vq->used->ring[vq->used->idx].len:%d\n\r", vq->used->ring[vq->used->idx].len);
        vq->used->idx = (vq->used->idx+1) % (vq->num);
        printk("res_desc addr:%d\n\r", res_desc->addr);
        printk("res_desc flags:%d\n\r", res_desc->flags);
        printk("res_desc len:%d\n\r", res_desc->len);
        printk("res_desc next:%d\n\r", res_desc->next);
    }

    // 更新 last_avail_idx 和 used 队列的索引
    virtio_gpio->requestq.last_avail_idx = vq->avail->idx;
    fence_sync();
    printk("virtio gpio request handled vq->used->idx %u\n\r", vq->used->idx);
    // 通知设备处理完成
    WRITE_ONCE(virtio_gpio->regs->interrupt_status, 1 << VIRTIO_USED_RING_UPDATE);
    vcpu_inject_hw_irq(cpu()->vcpu, virtio_gpio->interrupt_id);
}

bool virtio_gpio_handler(struct emul_access* emul_access) {
    struct virtio_gpio *virtio_gpio = &cpu()->vcpu->vm->virtio_gpio;
    virtio_regs *regs = virtio_gpio->regs;
    struct virt_queue *requestq = &virtio_gpio->requestq;
    uint8_t* config_space = (uint8_t*) regs->config;
    switch ((emul_access->addr - (vaddr_t)virtio_gpio->regs))
    {
    case VIRTIO_MMIO_MAGIC_VALUE:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->magic_value);
            printk("read magic_value (0x%x)\n\r", regs->magic_value);
        }
        break;
    case VIRTIO_MMIO_VERSION:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->version);
            printk("read version (0x%x)\n\r", regs->version);
        }
        break;
    case VIRTIO_MMIO_DEVICE_ID:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->device_id);
            printk("read device_id (0x%x)\n\r", regs->device_id);
        }
        break;
    case VIRTIO_MMIO_VENDOR_ID:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->vendor_id);
            printk("read vendor_id (0x%x)\n\r", regs->vendor_id);
        }
        break;
    case VIRTIO_MMIO_DEVICE_FEATURES:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->device_features);
            printk("read device_features (0x%x)\n\r", regs->device_features);
        }
        break;
    case VIRTIO_MMIO_DEVICE_FEATURES_SEL:
        if(emul_access->write) {
            WRITE_ONCE(regs->device_featuresSel, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write device_featuresSel (0x%x)\n\r", regs->device_featuresSel);
             // device_featuresSel = 0 => use feature bit 0 to 31
             // device_featuresSel = 1 => use feature bit 32 to 63
             if(regs->device_featuresSel == 0) {
                //VIRTIO_GPIO_F_IRQ (0) The device supports interrupts on GPIO lines
                //not support
                regs->device_features = 0;
            } else if(regs->device_featuresSel == 1) {
                //nothing
                regs->device_features = 1 << (VIRTIO_F_VERSION_1 % 32);
            }
        }
        break;
    case VIRTIO_MMIO_DRIVER_FEATURES:
        if(emul_access->write) {
            WRITE_ONCE(regs->driver_features, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write driver_features (0x%x)\n\r", regs->driver_features);
            if(regs->driver_features_sel == 0) {
                if(regs->driver_features == 1) {
                    printk("Virtio Gpio features negotiate fail\n\r");
                }
            } else if(regs->driver_features_sel == 1) {
                //nothing
            }
        }
        break;
    case VIRTIO_MMIO_DRIVER_FEATURES_SEL:
         if(emul_access->write) {
            WRITE_ONCE(regs->driver_features_sel, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
             printk("write driver_features_sel (0x%x)\n\r", regs->driver_features_sel);
        }
        break;
    case VIRTIO_MMIO_QUEUE_SEL:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_sel, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_sel (0x%x)\n\r", regs->queue_sel);
            if(regs->queue_sel == 0) {
                regs->queue_ready = requestq->queue_ready;
            }
        }
        break;
    case VIRTIO_MMIO_QUEUE_NUM_MAX:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->queue_num_max);
            printk("read queue_num_max (0x%x)\n\r", regs->queue_num_max);
        }
        break;
    case VIRTIO_MMIO_QUEUE_NUM:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_num, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_num (0x%x)\n\r", regs->queue_num);
        }
        break;
    case VIRTIO_MMIO_QUEUE_READY:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_ready, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
             printk("write queue_ready (0x%x)\n\r", regs->queue_ready);
            if(regs->queue_ready == 1) {
                vaddr_t desc = (vaddr_t)((vaddr_t)regs->queue_desc_high << 32) | (vaddr_t)regs->queue_desc_low;

                paddr_t p_desc;
                mem_translate(&cpu()->vcpu->vm->as, desc, &p_desc);
                struct ppages desc_page = {
                    .base = p_desc,
                    .num_pages = 1
                };
                vaddr_t v_desc = mem_alloc_vpage(&cpu()->as, SEC_HYP_GLOBAL, INVALID_VA, 1);
                if (v_desc != INVALID_VA) {
                    mem_map(&cpu()->as, v_desc, &desc_page, 1, PTE_HYP_FLAGS);
                }

                vaddr_t avail = (vaddr_t)((vaddr_t)regs->queue_avail_high << 32) | (vaddr_t)regs->queue_avail_low;

                paddr_t p_avail;
                mem_translate(&cpu()->vcpu->vm->as, avail, &p_avail);
                struct ppages avail_page = {
                    .base = p_avail,
                    .num_pages = 1
                };
                vaddr_t v_avail = mem_alloc_vpage(&cpu()->as, SEC_HYP_GLOBAL, INVALID_VA, 1);
                if (v_avail != INVALID_VA) {
                    mem_map(&cpu()->as, v_avail, &avail_page, 1, PTE_HYP_FLAGS);
                }

                vaddr_t used = (vaddr_t)((vaddr_t)regs->queue_used_high << 32) | (vaddr_t)regs->queue_used_low;
                
                paddr_t p_used;
                mem_translate(&cpu()->vcpu->vm->as, used, &p_used);
                struct ppages used_page = {
                    .base = p_used,
                    .num_pages = 1
                };
                vaddr_t v_used = mem_alloc_vpage(&cpu()->as, SEC_HYP_GLOBAL, INVALID_VA, 1);
                if (v_used != INVALID_VA) {
                    mem_map(&cpu()->as, v_used, &used_page, 1, PTE_HYP_FLAGS);
                }

                if(regs->queue_sel == 0) {
                    requestq->vq.num = regs->queue_num;
                    requestq->vq.desc = (struct virtq_desc*)v_desc;
                    requestq->vq.avail = (struct virtq_avail*)v_avail;
                    requestq->vq.used = (struct virtq_used*)v_used;
                    requestq->queue_ready = 1;
                }
            }
        }else {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->queue_ready);
            printk("read queue_ready (0x%x)\n\r", regs->queue_ready);
        }
        break;
    case VIRTIO_MMIO_QUEUE_NOTIFY:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_notify , (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_notify  (0x%x)\n\r", regs->queue_notify );
            virtio_gpio_req_handler(virtio_gpio);
        }
        break;
    case VIRTIO_MMIO_INTERRUPT_STATUS:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->interrupt_status);
            printk("read interrupt_status  (0x%x)\n\r", regs->interrupt_status );
        }
        break;
    case VIRTIO_MMIO_INTERRUPT_ACK:
         if(emul_access->write) {
            WRITE_ONCE(regs->interrupt_ack, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write interrupt_ack  (0x%x)\n\r", regs->interrupt_ack );
        }
        break;
    case VIRTIO_MMIO_STATUS:
         if(emul_access->write) {
            WRITE_ONCE(regs->status, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write status  (0x%x)\n\r", regs->status );
        }else {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->status);
            printk("read status  (0x%x)\n\r", regs->status );
        }
        break;
    case VIRTIO_MMIO_QUEUE_DESC_LOW:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_desc_low, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_desc_low  (0x%x)\n\r", regs->queue_desc_low );
        }
        break;
    case VIRTIO_MMIO_QUEUE_DESC_HIGH:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_desc_high, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_desc_high  (0x%x)\n\r", regs->queue_desc_high );
        }
        break;
    case VIRTIO_MMIO_QUEUE_AVAIL_LOW:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_avail_low, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_avail_low  (0x%x)\n\r", regs->queue_avail_low );
        }
        break;
    case VIRTIO_MMIO_QUEUE_AVAIL_HIGH:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_avail_high, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_avail_high  (0x%x)\n\r", regs->queue_avail_high );
        }
        break;
    case VIRTIO_MMIO_QUEUE_USED_LOW:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_used_low, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_used_low  (0x%x)\n\r", regs->queue_used_low );
        }
        break;
    case VIRTIO_MMIO_QUEUE_USED_HIGH:
        if(emul_access->write) {
            WRITE_ONCE(regs->queue_used_high, (uint32_t)vcpu_readreg(cpu()->vcpu, emul_access->reg));
            printk("write queue_used_high  (0x%x)\n\r", regs->queue_used_high );
        }
        break;
    case VIRTIO_MMIO_CONFIG_GENERATION:
        if(!emul_access->write) {
            vcpu_writereg(cpu()->vcpu, emul_access->reg, regs->config_generation);
            printk("read config_generation  (0x%x)\n\r", regs->config_generation );
        }
        break;
    // case 0x100:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[0]);
    //         printk("read config 0x100  (0x%x)\n\r", config_space[0] );
    //     }else {
    //         printk("write config[0]  (0x%x)\n\r", regs->config[0] );
    //     }
    //     break;
    // case 0x101:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[1]);
    //         printk("read config 0x101  (0x%x)\n\r", config_space[1]);
    //     }else {
    //         printk("write config 0x101  (0x%x)\n\r", emul_access->addr);
    //     }
    //         break;
    // case 0x102:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[2]);
    //         printk("read config 0x102  (0x%x)\n\r", config_space[2] );
    //     }else {
    //         printk("write config 0x102  (0x%x)\n\r", emul_access->addr);
    //     }

    //     break;
    //  case 0x103:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[3]);
    //         printk("read config 0x103 (0x%x)\n\r", config_space[3]);
    //     }else {
    //         printk("write config 0x103  (0x%x)\n\r", emul_access->addr);
    //     }
    //     break;
    // case 0x104:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[4]);
    //         printk("read config 0x104  (0x%x)\n\r", config_space[4] );
    //     }
    //     break;
    //   case 0x105:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[5]);
    //         printk("read config 0x105 (0x%x)\n\r", config_space[5] );
    //     }else {
    //         printk("write config 0x105  (0x%x)\n\r", emul_access->addr);
    //     }
    //     break;
    //       case 0x106:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[6]);
    //         printk("read config 0x106 (0x%x)\n\r", config_space[6] );
    //     }else {
    //         printk("write config 0x106  (0x%x)\n\r", emul_access->addr);
    //     }
    //     break;
    //       case 0x107:
    //     if(!emul_access->write) {
    //         vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[7]);
    //         printk("read config 0x107 (0x%x)\n\r", config_space[7] );
    //     }else {
    //         printk("write config 0x107  (0x%x)\n\r", emul_access->addr);
    //     }
    //     break;
    default:
        printk("In switch default\n\r");
        uint64_t offset = emul_access->addr - (vaddr_t)virtio_gpio->regs;
        if(offset >= VIRTIO_MMIO_CONFIG && offset < VIRTIO_MMIO_CONFIG + sizeof(struct virtio_gpio_config)) {
            if(!emul_access->write) {
                vcpu_writereg(cpu()->vcpu, emul_access->reg, config_space[offset - VIRTIO_MMIO_CONFIG]);
                printk("read config addr (0x%x) (0x%x)\n\r", offset, config_space[offset - VIRTIO_MMIO_CONFIG] );
            }
            break;
        }
        printk("regs address (0x%x)\n\r", (vaddr_t)virtio_gpio->regs);
        printk("virtio gpio data abort handle fail, unknown address (0x%x)\n\r", emul_access->addr);
        printk("sub ans (0x%x)\n\r", emul_access->addr - (vaddr_t)virtio_gpio->regs);
        return false;
    }
    return true;
}
static void virtio_gpio_lines_init(struct virtio_gpio *virtio_gpio, char *lines)
{
    int ln = 0;
    char number[10];  
    int i = 0, j = 0;

    while (lines[i] != '\0') {  // 遍历整个字符串
        if (lines[i] >= '0' && lines[i] <= '9') {  // 如果当前字符是数字
            number[j++] = lines[i];  // 存储数字
        } else if (lines[i] == ':') {  // 如果遇到冒号 ':'
            if (j > 0) {  // 如果已经读取到数字
                number[j] = '\0';  // 结束当前数字字符串
                // 手动将字符串转换为整数
                int num = 0;
                for (int k = 0; k < j; k++) {
                    num = num * 10 + (number[k] - '0');  // 字符转数字
                }
                virtio_gpio->vlines[ln].offset = num;
                virtio_gpio->vlines[ln].voffset = ln;
                ln++;
                printk("%d\n", num);  // 输出转换后的数字
                j = 0;  // 重置数字存储
            }
        }
        i++;
    }

    // 处理最后一个数字
    if (j > 0) {
        number[j] = '\0';  // 结束当前数字字符串
        // 手动将字符串转换为整数
        int num = 0;
        for (int k = 0; k < j; k++) {
            num = num * 10 + (number[k] - '0');  // 字符转数字
        }
        virtio_gpio->vlines[ln].offset = num;
        virtio_gpio->vlines[ln].voffset = ln;
        ln++;
        printk("%d\n", num);  // 输出最后一个数字
    }
    virtio_gpio->nvline = ln;
}

void virtio_gpio_init(struct vm *vm, struct virtio_mmio_region *virtio_mmio_region) {
    vaddr_t va = virtio_mmio_region->va;
    size_t size = virtio_mmio_region->size;
    printk("h1\n");
    vm->virtio_gpio.emul.va_base = va;
    vm->virtio_gpio.emul.size = size;
    vm->virtio_gpio.emul.handler = virtio_gpio_handler;
    printk("h2\n");
    vm_emul_add_mem(vm, &vm->virtio_gpio.emul); 

    printk("1=============\n\r");
    
    struct virtio_gpio* virtio_gpio = &vm->virtio_gpio;

    virtio_gpio->interrupt_id = virtio_mmio_region->interrupt_id;
    virtio_gpio->requestq.last_avail_idx = 0;
    vaddr_t regs_va = mem_alloc_page(1, SEC_HYP_GLOBAL, false);
    virtio_gpio->regs = (virtio_regs*) regs_va;
    virtio_gpio->regs->magic_value = VIRTIO_MAGIC;
    virtio_gpio->regs->version = VIRTIO_VERSION;
    virtio_gpio->regs->device_id = VIRTIO_ID_GPIO;
    virtio_gpio->regs->queue_num_max = 64;
    printk("h3\n");
    struct virtio_gpio_config *config  = (struct virtio_gpio_config*)&virtio_gpio->regs->config;
    config->ngpio = 10;
    config->gpio_names_size = 0;
    printk("'''''''''''''''''''''''''''''''''''\n");
    virtio_gpio_lines_init(virtio_gpio, virtio_mmio_region->lines);
    printk("2=============\n");
}



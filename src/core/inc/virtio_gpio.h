#ifndef VIRTIO_GPIO_H
#define VIRTIO_GPIO_H
#include <virtio.h>
#include <emul.h>
/* GPIO message types */
#define VIRTIO_GPIO_MSG_GET_LINE_NAMES 0x0001
#define VIRTIO_GPIO_MSG_GET_DIRECTION 0x0002
#define VIRTIO_GPIO_MSG_SET_DIRECTION 0x0003
#define VIRTIO_GPIO_MSG_GET_VALUE 0x0004
#define VIRTIO_GPIO_MSG_SET_VALUE 0x0005
#define VIRTIO_GPIO_MSG_SET_IRQ_TYPE 0x0006
/* GPIO Direction types */
#define VIRTIO_GPIO_DIRECTION_NONE 0x00
#define VIRTIO_GPIO_DIRECTION_OUT 0x01
#define VIRTIO_GPIO_DIRECTION_IN 0x02
/* GPIO interrupt types */
#define VIRTIO_GPIO_IRQ_TYPE_NONE 0x00
#define VIRTIO_GPIO_IRQ_TYPE_EDGE_RISING 0x01
#define VIRTIO_GPIO_IRQ_TYPE_EDGE_FALLING 0x02
#define VIRTIO_GPIO_IRQ_TYPE_EDGE_BOTH 0x03
#define VIRTIO_GPIO_IRQ_TYPE_LEVEL_HIGH 0x04
#define VIRTIO_GPIO_IRQ_TYPE_LEVEL_LOW 0x08


#define VIRTIO_GPIO_MAX_VLINES	(64)
struct virtio_gpio_line {
	char    name[32];		/* native gpio name */
	char	vname[32];		/* virtual gpio name */
	int	    offset;			/* offset in real chip */
	int	    voffset;		/* offset in virtual chip */
	int	    fd;			    /* native gpio line fd */
	uint32_t	    dir;			/* gpio direction */
	bool	busy;			/* gpio line request by kernel */
	uint32_t	    value;			/* gpio value */
	uint64_t  config;			/* gpio configuration */
	//struct gpio_chip *chip;	/* parent gpio chip */
	// struct gpio_irq_desc	*irq;	/* connect to irq descriptor */
};


struct virtio_gpio
{
    uint32_t nvline;
    struct virtio_gpio_line vlines[VIRTIO_GPIO_MAX_VLINES];
    struct emul_mem emul;
    irqid_t interrupt_id;
    
    virtio_regs *regs;

    struct virt_queue requestq;
};

struct virtio_gpio_config {
    uint16_t ngpio;
    uint8_t padding[2];
    uint32_t gpio_names_size;
};

struct virtio_gpio_request {
    uint16_t type;
    uint16_t gpio;
    uint32_t value;
};

/* Possible values of the status field */
#define VIRTIO_GPIO_STATUS_OK 0x0
#define VIRTIO_GPIO_STATUS_ERR 0x1
struct virtio_gpio_response {
    uint8_t status;
    uint8_t value;
};

struct vm;
void virtio_gpio_init(struct vm *vm, struct virtio_mmio_region *virtio_mmio_region);
bool virtio_gpio_handler(struct emul_access* emul_access);
#endif
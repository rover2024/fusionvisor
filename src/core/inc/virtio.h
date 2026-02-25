
#ifndef __VIRTIO_H__
#define __VIRTIO_H__

#include <fusionvisor.h>


//config
#define VIRTIO_MAGIC   0x74726976
#define VIRTIO_VERSION 0x2

// TODO: see virtio document
/* VirtIO device IDs. */
#define VIRTIO_ID_RESERVED  0x00
#define VIRTIO_ID_NETWORK	0x01
#define VIRTIO_ID_BLOCK		0x02
#define VIRTIO_ID_CONSOLE	0x03
#define VIRTIO_ID_ENTROPY	0x04
#define VIRTIO_ID_BALLOON_T	0x05
#define VIRTIO_ID_IOMEMORY	0x06
#define VIRTIO_ID_RPMSG     0x07
#define VIRTIO_ID_SCSI		0x08
#define VIRTIO_ID_9P		0x09
#define VIRTIO_ID_WLAN      0x0A
#define VIRTIO_ID_SERIAL	0x0B
#define VIRTIO_ID_CAIF      0x0C
#define VIRTIO_ID_BALLOON   0x1D
#define VIRTIO_ID_GPU       0x10
#define VIRTIO_ID_CLOCK     0x11
#define VIRTIO_ID_INPUT     0x12
#define VIRTIO_ID_SOCKET    0x13
#define VIRTIO_ID_CRYPTO    0x14
#define VIRTIO_ID_SIGNAL    0x15
#define VIRTIO_ID_PSTORE    0x16
#define VIRTIO_ID_IOMMU     0x17
#define VIRTIO_ID_MEMORY    0x18
#define VIRTIO_ID_AUDIO     0x19
#define VIRTIO_ID_FS        0x1A
#define VIRTIO_ID_PMEM      0x1B
#define VIRTIO_ID_RPMB      0x1C
#define VIRTIO_ID_HWSIM     0x1D
#define VIRTIO_ID_ENCODER   0x1E
#define VIRTIO_ID_DECODER   0x1F
#define VIRTIO_ID_SCMI      0x20
#define VIRTIO_ID_NITRO     0x21
#define VIRTIO_ID_I2C       0x22
#define VIRTIO_ID_WATCHDOG  0x23
#define VIRTIO_ID_CAN       0x24
#define VIRTIO_ID_PARAMETER 0x26
#define VIRTIO_ID_AUDIOPOLICY   0x27
#define VIRTIO_ID_BLUETOOTH 0x28
#define VIRTIO_ID_GPIO      0x29
#define VIRTIO_ID_RDMA      0x2A

#define VIRTIO_STATUS_ACKNOWLEDGE        (1)
#define VIRTIO_STATUS_DRIVER             (2)
#define VIRTIO_STATUS_FAILED             (128)
#define VIRTIO_STATUS_FEATURES_OK        (8)
#define VIRTIO_STATUS_DRIVER_OK          (4)
#define VIRTIO_STATUS_DEVICE_NEEDS_RESET (64)

#define wrap(x, len)   ((x) & ~(len))

#define VIRTIO_USED_RING_UPDATE		0
#define VIRTIO_CONFIG_CHANGE		1

/*
 * Control registers (offset) --> Copied from linux's virtio_mmio.h
 */

/* Magic value ("virt" string) - Read Only */
#define VIRTIO_MMIO_MAGIC_VALUE		    0x000

/* Virtio device version - Read Only */
#define VIRTIO_MMIO_VERSION			    0x004

/* Virtio device ID - Read Only */
#define VIRTIO_MMIO_DEVICE_ID		    0x008

/* Virtio vendor ID - Read Only */
#define VIRTIO_MMIO_VENDOR_ID		    0x00c

/* Bitmask of the features supported by the host (device)
 * (32 bits per set) - Read Only */
#define VIRTIO_MMIO_HOST_FEATURES		0x010
#define VIRTIO_MMIO_DEVICE_FEATURES		\
				VIRTIO_MMIO_HOST_FEATURES

/* Host (device) features set selector - Write Only */
#define VIRTIO_MMIO_HOST_FEATURES_SEL	0x014
#define VIRTIO_MMIO_DEVICE_FEATURES_SEL	\
				VIRTIO_MMIO_HOST_FEATURES_SEL

/* Bitmask of features activated by the guest (driver)
 * (32 bits per set) - Write Only */
#define VIRTIO_MMIO_GUEST_FEATURES		0x020
#define VIRTIO_MMIO_DRIVER_FEATURES		\
				VIRTIO_MMIO_GUEST_FEATURES

/* Activated features set selector by the guest (driver) - Write Only */
#define VIRTIO_MMIO_GUEST_FEATURES_SEL	0x024
#define VIRTIO_MMIO_DRIVER_FEATURES_SEL	\
				VIRTIO_MMIO_GUEST_FEATURES_SEL

/* Guest's memory page size in bytes - Write Only */
#define VIRTIO_MMIO_GUEST_PAGE_SIZE		0x028

/* Queue selector - Write Only */
#define VIRTIO_MMIO_QUEUE_SEL		    0x030

/* Maximum size of the currently selected queue - Read Only */
#define VIRTIO_MMIO_QUEUE_NUM_MAX		0x034

/* Queue size for the currently selected queue - Write Only */
#define VIRTIO_MMIO_QUEUE_NUM		    0x038

/* Used Ring alignment for the currently selected queue - Write Only */
#define VIRTIO_MMIO_QUEUE_ALIGN		    0x03c

/* PFN for the currently selected queue - Read Write */
#define VIRTIO_MMIO_QUEUE_PFN		    0x040

/* Ready bit for the currently selected queue - Read Write */
#define VIRTIO_MMIO_QUEUE_READY		    0x044

/* Queue notifier - Write Only */
#define VIRTIO_MMIO_QUEUE_NOTIFY		0x050

/* Interrupt status - Read Only */
#define VIRTIO_MMIO_INTERRUPT_STATUS	0x060

/* Interrupt acknowledge - Write Only */
#define VIRTIO_MMIO_INTERRUPT_ACK		0x064

/* Device status register - Read Write */
#define VIRTIO_MMIO_STATUS			    0x070

/* Selected queue's Descriptor Table address, 64 bits in two halves */
#define VIRTIO_MMIO_QUEUE_DESC_LOW		0x080
#define VIRTIO_MMIO_QUEUE_DESC_HIGH		0x084

/* Selected queue's Available Ring address, 64 bits in two halves */
#define VIRTIO_MMIO_QUEUE_AVAIL_LOW		0x090
#define VIRTIO_MMIO_QUEUE_AVAIL_HIGH	0x094

/* Selected queue's Used Ring address, 64 bits in two halves */
#define VIRTIO_MMIO_QUEUE_USED_LOW		0x0a0
#define VIRTIO_MMIO_QUEUE_USED_HIGH		0x0a4

/* Remote Backend Information */
#define VIRTIO_MMIO_BACKEND_TYPE		0x0e4
#define VIRTIO_MMIO_REMOTE_IP			0x0e8
#define VIRTIO_MMIO_REMOTE_PORT			0x0f8

/* Configuration atomicity value */
#define VIRTIO_MMIO_CONFIG_GENERATION	0x0fc

/* The config space is defined by each driver as
 * the per-driver configuration space - Read Write */
#define VIRTIO_MMIO_CONFIG			    0x100

/*
 * Interrupt flags (re: interrupt status & acknowledge registers)
 */

#define VIRTIO_MMIO_INT_VRING		(1 << 0)
#define VIRTIO_MMIO_INT_CONFIG		(1 << 1)

#define VIRTIO_MMIO_MAX_VQ			3
#define VIRTIO_MMIO_MAX_CONFIG		1
#define VIRTIO_MMIO_IO_SIZE			0x200

// MMIO Device Register Layout according to virtio spec
//typedef volatile struct __attribute__((packed)) {
typedef volatile struct{
	uint32_t magic_value;
	uint32_t version;
	uint32_t device_id;
	uint32_t vendor_id;
	uint32_t device_features;
	uint32_t device_featuresSel;
	uint32_t _reserved0[2];
	uint32_t driver_features;
	uint32_t driver_features_sel;
	uint32_t _reserved1[2];
	uint32_t queue_sel;
	uint32_t queue_num_max;
	uint32_t queue_num;
	uint32_t _reserved2[2];
	uint32_t queue_ready;
	uint32_t _reserved3[2];
	uint32_t queue_notify;
	uint32_t _reserved4[3];
	uint32_t interrupt_status;
	uint32_t interrupt_ack;
	uint32_t _reserved5[2];
	uint32_t status;
	uint32_t _reserved6[3];
	uint32_t queue_desc_low;
	uint32_t queue_desc_high;
	uint32_t _reserved7[2];
	uint32_t queue_avail_low;
	uint32_t queue_avail_high;
	uint32_t _reserved8[2];
	uint32_t queue_used_low;
	uint32_t queue_used_high;
	uint32_t _reserved9[15];
	uint32_t config_generation;
	uint32_t config[0];
} virtio_regs;

#define WRITE_ONCE(var, val) \
        (*((volatile typeof(val) *)(&(var))) = (val))

#define READ_ONCE(var) (*((volatile typeof(var) *)(&(var))))

//todo hml virtio need to be replaced
#define mb()                          \
    {                                 \
        asm volatile("DSB ISH"); \
    }



// struct 

// Virtio general macro
#define nelem(x) (sizeof(x) / sizeof(x[0]))

// FIXME: qalign in linux is 4k
#define qalign                      8

#define VIRTQ_DESC_ALIGN_SIZE       16
#define VIRTQ_AVAIL_ALIGN_SIZE      2
#define VIRTQ_USED_ALIGN_SIZE       4

/*
 * The maximum virtqueue size is 2^15. Use that value as the end of
 * descriptor chain terminator since it will never be a valid index
 * in the descriptor table. This is used to verify we are correctly
 * handling vq_free_cnt.
 */
#define VIRTQ_DESC_CHAIN_END 32768

/* This marks a buffer as continuing via the next field. */
#define VIRTQ_DESC_F_NEXT           1
/* This marks a buffer as write-only (otherwise read-only). */
#define VIRTQ_DESC_F_WRITE          2
/* This means the buffer contains a list of buffer descriptors. */
#define VIRTQ_DESC_F_INDIRECT       4
/* The device uses this in used->flags to advise the driver: don't kick me
* when you add a buffer. It's unreliable, so it's simply an
* optimization. */
#define VIRTQ_USED_F_NO_NOTIFY      1
/* The driver uses this in avail->flags to advise the device: don't
* interrupt me when you consume a buffer. It's unreliable, so it's
* simply an optimization. */
#define VIRTQ_AVAIL_F_NO_INTERRUPT  1
/* Support for indirect descriptors */
#define VIRTIO_F_INDIRECT_DESC      28
/* Support for avail_event and used_event fields */
#define VIRTIO_F_EVENT_IDX          29
/* Arbitrary descriptor layouts. */
#define VIRTIO_F_ANY_LAYOUT         27
/* virt_queue descriptors: 16 bytes.
* These can chain together via "next". */
struct virtq_desc {
    /* Address (guest-physical). */
	//todo hml if bit 32 need to change
// #ifdef ARCH_CPU_64BIT
//     uint64 addr;
// #endif
// #ifdef ARCH_CPU_32BIT
//     uint32_t addr;
// #endif
	uint64_t addr;
    /* Length. */
    uint32_t len;
    /* The flags as indicated above. */
    uint16_t flags;
    /* We chain unused descriptors via this, too */
    uint16_t next;
};

struct virtq_avail {
    uint16_t flags;
    uint16_t idx;
    uint16_t ring[];
    /* Only if VIRTIO_F_EVENT_IDX: uint16 used_event; */
};

/* uint32_t is used here for ids for padding reasons. */
struct virtq_used_elem {
    /* Index of start of used descriptor chain. */
    uint32_t id;
    /*
    * The number of bytes written into the device writable portion of
    * the buffer described by the descriptor chain.
    */    
    uint32_t len;
};

typedef struct virtq_used_elem __attribute__((aligned(VIRTQ_USED_ALIGN_SIZE)))
    virtq_used_elem_t;

struct virtq_used {
    uint16_t flags;
    uint16_t idx;
    virtq_used_elem_t ring[];
    /* Only if VIRTIO_F_EVENT_IDX: uint16 avail_event; */
};

// typedef struct virtq_desc __attribute__((aligned(VIRTQ_DESC_ALIGN_SIZE)))
//     virtq_desc_t;
// typedef struct virtq_avail __attribute__((aligned(VIRTQ_AVAIL_ALIGN_SIZE)))
//     virtq_avail_t;
// typedef struct virtq_used __attribute__((aligned(VIRTQ_USED_ALIGN_SIZE)))
//     virtq_used_t;

struct virtq {
	unsigned int num;
    struct virtq_desc *desc;
    struct virtq_avail *avail;
    struct virtq_used *used;
};

struct virt_queue {
	uint16_t last_avail_idx;
	struct virtq vq;
	uint32_t queue_ready;
};


/*Structure of virtio device features*/
struct virtio_cap 
{
	char *name;
	uint32_t bit;
	int support;
	char *help;
};


// general virtio device capabilities
#define VIRTIO_INDP_CAPS                                                       \
	{ "VIRTIO_F_INDIRECT_DESC", 28, 0,                            \
	  "Negotiating this feature indicates that the driver can use"         \
	  " descriptors with the VIRTQ_DESC_F_INDIRECT flag set, as"           \
	  " described in 2.4.5.3 Indirect Descriptors." },                     \
	{ "VIRTIO_F_EVENT_IDX", 29, 0,                        \
	"This feature enables the used_event and the avail_event "   \
	"fields"                                                     \
	" as described in 2.4.7 and 2.4.8." },                       \
	{ "VIRTIO_F_VERSION_1", 32, 0,                             \
	"This indicates compliance with this specification, giving " \
	"a"                                                          \
	" simple way to detect legacy devices or drivers." },

struct virtio_mmio_region {
	vaddr_t va;
	size_t size;
	unsigned long device_id;
	irqid_t interrupt_id;
	char *lines;
};


#define VIRTIO_F_VERSION_1 32

#endif
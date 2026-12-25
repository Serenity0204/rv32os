#include "kernel.h"

// A virtio block device (the disk) of the QEMU virt machine, "modern" MMIO.
// The machine has 8 virtio slots; the disk can be in any of them.
#define VIRTIO_SLOTS 8
#define VIRTIO_BASE(slot) (0x10001000 + (slot) * 0x1000)
#define VIRTIO_IRQ(slot) (1 + (slot))

#define REG(offset) (*(volatile uint32_t *)(base + (offset)))
#define MAGIC REG(0x000) // "virt"
#define VERSION REG(0x004)
#define DEVICE_ID REG(0x008) // 2: block device
#define DRIVER_FEATURES REG(0x020)
#define DRIVER_FEATURES_SEL REG(0x024)
#define QUEUE_SEL REG(0x030)
#define QUEUE_NUM_MAX REG(0x034)
#define QUEUE_NUM REG(0x038)
#define QUEUE_READY REG(0x044)
#define QUEUE_NOTIFY REG(0x050)
#define INTERRUPT_STATUS REG(0x060)
#define INTERRUPT_ACK REG(0x064)
#define STATUS REG(0x070)
#define QUEUE_DESC_LOW REG(0x080)
#define QUEUE_DESC_HIGH REG(0x084)
#define QUEUE_AVAIL_LOW REG(0x090)
#define QUEUE_AVAIL_HIGH REG(0x094)
#define QUEUE_USED_LOW REG(0x0a0)
#define QUEUE_USED_HIGH REG(0x0a4)

#define STATUS_ACKNOWLEDGE 1
#define STATUS_DRIVER 2
#define STATUS_DRIVER_OK 4
#define STATUS_FEATURES_OK 8

#define QUEUE_SIZE 8
#define SECTOR_SIZE 512

// The queue: three structures in our memory that the device reads and writes.
struct descriptor
{
    uint64_t addr;
    uint32_t len;
    uint16_t flags, next;
};
#define DESC_NEXT 1  // the chain continues at next
#define DESC_WRITE 2 // the device writes this buffer (else it reads it)

struct avail_ring // driver -> device
{
    uint16_t flags, idx, ring[QUEUE_SIZE];
};

struct used_ring // device -> driver
{
    uint16_t flags, idx;
    struct
    {
        uint32_t id, len;
    } ring[QUEUE_SIZE];
};

struct request_header
{
    uint32_t type; // 0: read, 1: write
    uint32_t reserved;
    uint64_t sector;
};

static struct descriptor desc[QUEUE_SIZE] __attribute__((aligned(16)));
static struct avail_ring avail;
static volatile struct used_ring used;
static struct request_header header;
static volatile uint8_t result; // written by the device, 0 is success

static uint32_t base;      // registers of the disk, 0 if there is none
static uint16_t used_seen; // how much of the used ring we have handled
static int busy;           // one request at a time
int virtio_irq;

// Memory accesses before this stay before it, for the compiler and the hart.
static void fence(void)
{
    asm volatile("fence" : : : "memory");
}

void virtio_init(void)
{
    for (int slot = 0; slot < VIRTIO_SLOTS; slot++)
    {
        base = VIRTIO_BASE(slot);
        if (MAGIC != 0x74726976 || VERSION != 2 || DEVICE_ID != 2)
        {
            continue;
        }

        STATUS = 0; // reset
        STATUS = STATUS_ACKNOWLEDGE;
        STATUS = STATUS_ACKNOWLEDGE | STATUS_DRIVER;

        // Take no optional feature, only bit 32: "I speak virtio 1".
        DRIVER_FEATURES_SEL = 0;
        DRIVER_FEATURES = 0;
        DRIVER_FEATURES_SEL = 1;
        DRIVER_FEATURES = 1;
        STATUS = STATUS_ACKNOWLEDGE | STATUS_DRIVER | STATUS_FEATURES_OK;
        assert(STATUS & STATUS_FEATURES_OK);

        // Tell the device where queue 0 is.
        QUEUE_SEL = 0;
        assert(QUEUE_NUM_MAX >= QUEUE_SIZE);
        QUEUE_NUM = QUEUE_SIZE;
        QUEUE_DESC_LOW = (uint32_t)desc;
        QUEUE_DESC_HIGH = 0;
        QUEUE_AVAIL_LOW = (uint32_t)&avail;
        QUEUE_AVAIL_HIGH = 0;
        QUEUE_USED_LOW = (uint32_t)&used;
        QUEUE_USED_HIGH = 0;
        QUEUE_READY = 1;
        STATUS = STATUS_ACKNOWLEDGE | STATUS_DRIVER | STATUS_FEATURES_OK | STATUS_DRIVER_OK;

        virtio_irq = VIRTIO_IRQ(slot);
        plic_enable(virtio_irq);
        return;
    }
    base = 0;
    kprintf("no disk\n");
}

// Reads or writes one block. buf is DISK_BLOCK bytes of kernel memory.
// Returns -1 if the disk reports an error.
int disk_rw(uint32_t block, void *buf, int write)
{
    if (base == 0)
    {
        return -1;
    }
    while (busy)
    {
        sleep(&busy);
    }
    busy = 1;

    header.type = write;
    header.reserved = 0;
    header.sector = (uint64_t)block * (DISK_BLOCK / SECTOR_SIZE);
    result = 0xff;

    // A request is a chain of three buffers: header, data, result.
    desc[0].addr = (uint32_t)&header;
    desc[0].len = sizeof(header);
    desc[0].flags = DESC_NEXT;
    desc[0].next = 1;
    desc[1].addr = (uint32_t)buf;
    desc[1].len = DISK_BLOCK;
    desc[1].flags = DESC_NEXT | (write ? 0 : DESC_WRITE);
    desc[1].next = 2;
    desc[2].addr = (uint32_t)&result;
    desc[2].len = 1;
    desc[2].flags = DESC_WRITE;

    avail.ring[avail.idx % QUEUE_SIZE] = 0; // the chain starts at desc[0]
    fence();                                // the entry before the index
    avail.idx++;
    fence(); // the index before the notification
    QUEUE_NOTIFY = 0;

    if (current != 0)
    {
        // Interrupts are off, so the interrupt cannot slip in between the
        // test and sleep(). Others run while we wait.
        while (used.idx == used_seen)
        {
            sleep(&used_seen);
        }
    }
    else
    {
        // At boot there is no process to put to sleep: poll.
        while (used.idx == used_seen)
        {
        }
        INTERRUPT_ACK = INTERRUPT_STATUS;
    }
    used_seen++;
    fence(); // the device's data before we read it

    int status = result == 0 ? 0 : -1;
    busy = 0;
    wakeup(&busy);
    return status;
}

void virtio_intr(void)
{
    INTERRUPT_ACK = INTERRUPT_STATUS;
    wakeup(&used_seen);
}

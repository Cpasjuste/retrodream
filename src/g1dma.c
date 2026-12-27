//
// Dreamcast IDE (g1 ata) dma transfers, without the kos blocking mode.
//
// kos starts the transfer, then waits for a semaphore which is only signaled by the interrupt handler if a thread is
// already waiting: if the thread is preempted between the two, and the transfer finishes in the meantime, the signal
// is lost and the thread waits forever (with the fatfs mutex locked, so the next file access also hangs).
//
// dc_bdev.c (fatfs) is compiled with "g1_ata_blockdev_for_device" renamed to "g1dma_blockdev_for_device".
//

#ifdef __DREAMCAST__

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <arch/timer.h>
#include <dc/g1ata.h>
#include <kos/blockdev.h>
#include <kos/thread.h>

#define ATA_ALTSTATUS   (*(volatile uint8_t *) 0xA05F7018)
#define ATA_STATUS      (*(volatile uint8_t *) 0xA05F709C)
#define ATA_SR_ERR      0x01
#define ATA_SR_DRQ      0x08
#define ATA_SR_DF       0x20
#define ATA_SR_BSY      0x80
#define ATA_TIMEOUT_MS  1000

// same as kos "ata_devdata_t" (g1ata.c)
typedef struct {
    uint64_t block_count;
    uint64_t start_block;
    uint64_t end_block;
} ata_devdata_t;

static int dma_finished(void *data) {
    (void) data;
    return !g1_dma_in_progress();
}

// wait for a transfer started without blocking
static int dma_wait(void) {
#ifndef NDEBUG
    static unsigned int count = 0, lost = 0;
    count++;
    if (!g1_dma_in_progress()) {
        lost++;
        printf("g1dma: transfer finished before waiting for it (%u of %u), kos would have waited forever\n",
               lost, count);
    }
#endif

    thd_poll(dma_finished, NULL, 0);

    // the bus is unlocked by the interrupt handler, once the transfer is really done
    if (g1_ata_mutex_lock()) {
        return -1;
    }

    // the interrupt handler selects the gd-rom drive back: select the hard drive to get its status
    g1_ata_select_device(G1_ATA_SLAVE | G1_ATA_LBA_MODE);
    for (int i = 0; i < 5; i++) {
        // the status is only valid after 400ns
        (void) ATA_ALTSTATUS;
    }

    int ret = 0;
    const uint64_t start = timer_ms_gettime64();
    while (ATA_ALTSTATUS & (ATA_SR_BSY | ATA_SR_DRQ)) {
        if (timer_ms_gettime64() - start > ATA_TIMEOUT_MS) {
            ret = -1;
            break;
        }
    }
    // this also acknowledges the drive interrupt
    if (ATA_STATUS & (ATA_SR_ERR | ATA_SR_DF)) {
        ret = -1;
    }

    g1_ata_mutex_unlock();

    if (ret) {
        printf("g1dma: transfer error\n");
        errno = EIO;
    }
    return ret;
}

static int read_blocks(const kos_blockdev_t *d, uint64_t block, size_t count, void *buf) {
    const ata_devdata_t *data = (const ata_devdata_t *) d->dev_data;

    if (block + count > data->end_block) {
        errno = EOVERFLOW;
        return -1;
    }
    if (!count) {
        return 0;
    }
    if (g1_ata_read_lba_dma(block + data->start_block, count, buf, 0) < 0) {
        return -1;
    }
    return dma_wait();
}

static int write_blocks(const kos_blockdev_t *d, uint64_t block, size_t count, const void *buf) {
    const ata_devdata_t *data = (const ata_devdata_t *) d->dev_data;

    if (block + count > data->end_block) {
        errno = EOVERFLOW;
        return -1;
    }
    if (!count) {
        return 0;
    }
    if (g1_ata_write_lba_dma(block + data->start_block, count, buf, 0) < 0) {
        return -1;
    }
    return dma_wait();
}

int g1dma_blockdev_for_device(int dma, kos_blockdev_t *rv) {
    kos_blockdev_t pio;

    if (g1_ata_blockdev_for_device(dma, rv)) {
        return -1;
    }

    // kos returns a pio device if the drive doesn't support dma
    if (dma && !g1_ata_blockdev_for_device(0, &pio)) {
        if (rv->read_blocks != pio.read_blocks) {
            rv->read_blocks = read_blocks;
            rv->write_blocks = write_blocks;
        }
        pio.shutdown(&pio);
    }

    return 0;
}

#endif

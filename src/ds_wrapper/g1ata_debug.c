//
// G1 ATA (IDE) multi-sector PIO write diagnostic (DS_FATFS_DEBUG builds only).
//
// dreamshell fatfs "dc_bdev.c" is built with g1_ata_blockdev_for_partition/device renamed to the functions below
// (see CMakeLists.txt), which call the real kos functions then replace the PIO "write_blocks" callback:
// - single sector writes use the kos function (unchanged)
// - multi-sector writes use an instrumented copy of kos g1_ata_write_lba (same register sequence),
//   logging the device status at each step, with timeouts instead of endless waits
//

#include <stdint.h>
#include <stdio.h>
#include <errno.h>
#include <arch/timer.h>
#include <dc/g1ata.h>
#include <kos/blockdev.h>
#include <kos/dbglog.h>

// registers and status bits (same as kos g1ata.c)
#define G1_ATA_ALTSTATUS        0xA05F7018
#define G1_ATA_DATA             0xA05F7080
#define G1_ATA_ERROR            0xA05F7084
#define G1_ATA_SECTOR_COUNT     0xA05F7088
#define G1_ATA_LBA_LOW          0xA05F708C
#define G1_ATA_LBA_MID          0xA05F7090
#define G1_ATA_LBA_HIGH         0xA05F7094
#define G1_ATA_COMMAND_REG      0xA05F709C

#define G1_ATA_SR_ERR   0x01
#define G1_ATA_SR_DRQ   0x08
#define G1_ATA_SR_DF    0x20
#define G1_ATA_SR_DRDY  0x40
#define G1_ATA_SR_BSY   0x80

#define ATA_CMD_WRITE_SECTORS       0x30
#define ATA_CMD_WRITE_SECTORS_EXT   0x34

#define OUT8(addr, data)    (*((volatile uint8_t *) (addr)) = (data))
#define OUT16(addr, data)   (*((volatile uint16_t *) (addr)) = (data))
#define IN8(addr)           (*((volatile uint8_t *) (addr)))

#define WAIT_TIMEOUT_MS 3000

// kos g1ata.c block device private data
typedef struct ata_devdata {
    uint64_t block_count;
    uint64_t start_block;
    uint64_t end_block;
} ata_devdata_t;

static int (*kos_write_blocks)(const kos_blockdev_t *d, uint64_t block, size_t count, const void *buf) = NULL;

// wait until (status & clear_mask) == 0 and (status & set_mask) == set_mask, an error, or a timeout
static int dbg_wait(const char *what, uint8_t clear_mask, uint8_t set_mask, uint8_t *out_status) {
    uint64_t start = timer_ms_gettime64();
    uint8_t st = IN8(G1_ATA_ALTSTATUS);
    uint32_t loops = 0;

    while ((st & clear_mask) || ((st & set_mask) != set_mask)) {
        if (set_mask && (st & (G1_ATA_SR_ERR | G1_ATA_SR_DF))) {
            dbglog(DBG_ERROR, "G1DBG: %s: device error: status=%02x error=%02x (%lu loops, %lu ms)\n",
                   what, st, IN8(G1_ATA_ERROR), (unsigned long) loops,
                   (unsigned long) (timer_ms_gettime64() - start));
            if (out_status) *out_status = st;
            return -1;
        }
        if (timer_ms_gettime64() - start > WAIT_TIMEOUT_MS) {
            dbglog(DBG_ERROR, "G1DBG: %s: TIMEOUT: status=%02x error=%02x (%lu loops)\n",
                   what, st, IN8(G1_ATA_ERROR), (unsigned long) loops);
            if (out_status) *out_status = st;
            return -1;
        }
        st = IN8(G1_ATA_ALTSTATUS);
        loops++;
    }

    dbglog(DBG_DEBUG, "G1DBG: %s: ok: status=%02x (%lu loops, %lu ms)\n",
           what, st, (unsigned long) loops, (unsigned long) (timer_ms_gettime64() - start));
    if (out_status) *out_status = st;
    return 0;
}

// instrumented copy of kos g1_ata_write_lba
static int dbg_write_lba(uint64_t sector, size_t count, const void *buf) {
    const uint8_t *ptr = (const uint8_t *) buf;
    int lba28 = ((sector + count) < 0x0FFFFFFF) && (count <= 256);
    uint8_t st;
    char what[48];
    int rv = 0;

    dbglog(DBG_DEBUG, "G1DBG: write %lu sectors at %lu (%s), buf=%p, status=%02x\n",
           (unsigned long) count, (unsigned long) sector, lba28 ? "lba28" : "lba48",
           buf, IN8(G1_ATA_ALTSTATUS));

    if (g1_ata_mutex_lock()) {
        dbglog(DBG_ERROR, "G1DBG: mutex lock failed\n");
        return -1;
    }

    if (dbg_wait("initial !bsy !drq", G1_ATA_SR_BSY | G1_ATA_SR_DRQ, 0, &st)) {
        rv = -1;
        goto out;
    }

    if (lba28) {
        g1_ata_select_device(G1_ATA_SLAVE | G1_ATA_LBA_MODE | ((sector >> 24) & 0x0F));
    } else {
        g1_ata_select_device(G1_ATA_SLAVE | G1_ATA_LBA_MODE);
        OUT8(G1_ATA_SECTOR_COUNT, (uint8_t) (count >> 8));
        OUT8(G1_ATA_LBA_LOW, (uint8_t) ((sector >> 24) & 0xFF));
        OUT8(G1_ATA_LBA_MID, (uint8_t) ((sector >> 32) & 0xFF));
        OUT8(G1_ATA_LBA_HIGH, (uint8_t) ((sector >> 40) & 0xFF));
    }
    OUT8(G1_ATA_SECTOR_COUNT, (uint8_t) count);
    OUT8(G1_ATA_LBA_LOW, (uint8_t) ((sector >> 0) & 0xFF));
    OUT8(G1_ATA_LBA_MID, (uint8_t) ((sector >> 8) & 0xFF));
    OUT8(G1_ATA_LBA_HIGH, (uint8_t) ((sector >> 16) & 0xFF));

    if (dbg_wait("before command !bsy drdy", G1_ATA_SR_BSY, G1_ATA_SR_DRDY, &st)) {
        rv = -1;
        goto out;
    }

    OUT8(G1_ATA_COMMAND_REG, lba28 ? ATA_CMD_WRITE_SECTORS : ATA_CMD_WRITE_SECTORS_EXT);
    dbglog(DBG_DEBUG, "G1DBG: command %02x sent, status=%02x\n",
           lba28 ? ATA_CMD_WRITE_SECTORS : ATA_CMD_WRITE_SECTORS_EXT, IN8(G1_ATA_ALTSTATUS));

    for (size_t i = 0; i < count; i++) {
        snprintf(what, sizeof(what), "sector %u/%u drq", (unsigned) i + 1, (unsigned) count);
        if (dbg_wait(what, G1_ATA_SR_BSY, G1_ATA_SR_DRQ, &st)) {
            rv = -1;
            goto out;
        }
        for (int j = 0; j < 256; j++) {
            OUT16(G1_ATA_DATA, (uint16_t) (ptr[0] | (ptr[1] << 8)));
            ptr += 2;
        }
        dbglog(DBG_DEBUG, "G1DBG: sector %u/%u sent, status=%02x\n",
               (unsigned) i + 1, (unsigned) count, IN8(G1_ATA_ALTSTATUS));
    }

    if (dbg_wait("final !bsy !drq", G1_ATA_SR_BSY | G1_ATA_SR_DRQ, 0, &st)) {
        rv = -1;
        goto out;
    }

out:
    g1_ata_mutex_unlock();
    if (rv < 0) {
        errno = EIO;
    }
    dbglog(DBG_DEBUG, "G1DBG: write done: rv=%i\n", rv);
    return rv;
}

static int dbg_write_blocks(const kos_blockdev_t *d, uint64_t block, size_t count, const void *buf) {
    ata_devdata_t *data = (ata_devdata_t *) d->dev_data;

    if (count <= 1 || !kos_write_blocks) {
        return kos_write_blocks ? kos_write_blocks(d, block, count, buf) : -1;
    }

    if (block + count > data->end_block) {
        errno = EOVERFLOW;
        return -1;
    }

    return dbg_write_lba(block + data->start_block, count, buf);
}

static void hook(kos_blockdev_t *rv, int dma) {
    // only hook the lba pio block device (fatfs uses it for writes on dreamcast)
    if (!dma && g1_ata_lba_mode() && rv && rv->write_blocks && rv->write_blocks != dbg_write_blocks) {
        kos_write_blocks = rv->write_blocks;
        rv->write_blocks = dbg_write_blocks;
        dbglog(DBG_INFO, "G1DBG: ide pio writes hooked\n");
    }
}

int rd_g1_ata_blockdev_for_partition(int partition, int dma, kos_blockdev_t *rv, uint8_t *partition_type) {
    int ret = g1_ata_blockdev_for_partition(partition, dma, rv, partition_type);
    if (ret == 0) {
        hook(rv, dma);
    }
    return ret;
}

int rd_g1_ata_blockdev_for_device(int dma, kos_blockdev_t *rv) {
    int ret = g1_ata_blockdev_for_device(dma, rv);
    if (ret == 0) {
        hook(rv, dma);
    }
    return ret;
}

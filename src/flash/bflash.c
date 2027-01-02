//
// Driver of the bios flash chip, by SWAT (http://www.dc-swat.ru) and jfdelnero
//
// From DreamShell (https://github.com/DC-SWAT/DreamShell, modules/bflash, version 1.6.1): only what is used to write a
// bios, see biosflash.cpp. The code which talks to the chip is not modified.
// License of this file: PolyForm Noncommercial 1.0.0 <https://polyformproject.org/licenses/noncommercial/1.0.0>
// Copyright (c) 2009-2014, 2025 SWAT
//

#ifdef __DREAMCAST__

#include <stdio.h>
#include <string.h>
#include <kos.h>
#include "bflash.h"

#define ADDR_MANUFACTURER               0x0000
#define ADDR_DEVICE_ID                  0x0002
#define ADDR_SECTOR_LOCK                0x0004
#define ADDR_HANDSHAKE                  0x0006

/* Byte mode */
#define ADDR_UNLOCK_1_BM                0x0AAA
#define ADDR_UNLOCK_2_BM                0x0555

/* Word mode */
#define ADDR_UNLOCK_1_WM                0x0555
#define ADDR_UNLOCK_2_WM                0x02AA

/* JEDEC */
/* words to put on A14-A0 without A-1 (Q15) ! -> The address need to be shifted. */
#define ADDR_UNLOCK_1_JEDEC             (0x5555<<1)
#define ADDR_UNLOCK_2_JEDEC             (0x2AAA<<1)

#define CMD_UNLOCK_DATA_1               0x00AA
#define CMD_UNLOCK_DATA_2               0x0055
#define CMD_MANUFACTURER_UNLOCK_DATA    0x0090
#define CMD_UNLOCK_BYPASS_MODE          0x0020
#define CMD_PROGRAM_UNLOCK_DATA         0x00A0
#define CMD_SLEEP                       0x00C0
#define CMD_ABORT                       0x00E0
#define CMD_RESET_DATA                  0x00F0
#define CMD_SECTOR_ERASE_UNLOCK_DATA    0x0080
#define CMD_SECTOR_ERASE_UNLOCK_DATA_2  0x0030
#define CMD_ERASE_ALL                   0x0010
#define CMD_ERASE_SUSPEND               0x00B0
#define CMD_ERASE_RESUME                0x0030
#define CMD_UNLOCK_SECTOR               0x0060
#define CMD_CFI_QUERY                   0x0062

#define D6_MASK                         0x40 /* Ready bit */
#define D7_MASK                         0x80 /* Data polling bit */

#define SEGA_FLASH_DEVICE_ID            0xFF28 /* The "SEGA ID" is just the data read back from the ROM at the address 0 and 2... */

static const bflash_manufacturer_t bflash_manufacturers[] =
{
	{ "AMD",                0x0001 },
	{ "STMicroelectronics", 0x0020 },
	{ "Macronix",           0x00C2 },
	{ "AMIC",               0x0037 },
	{ "ESMT",               0x008C },
	{ "Sega",               0x00FF },
	{ "Unknown",            0x0000 }
};

static uint32_t sectors_29_800_t[] = {
	0x00000, 0x10000, 0x20000, 0x30000,
	0x40000, 0x50000, 0x60000, 0x70000,
	0x80000, 0x90000, 0xA0000, 0xB0000,
	0xC0000, 0xD0000, 0xE0000, 0xF0000,
	0xF8000, 0xFA000, 0xFC000
};

static uint32_t sectors_29_800_b[] = {
	0x00000, 0x04000, 0x06000, 0x08000,
	0x10000, 0x20000, 0x30000, 0x40000,
	0x50000, 0x60000, 0x70000, 0x80000,
	0x90000, 0xA0000, 0xB0000, 0xC0000,
	0xD0000, 0xE0000, 0xF0000
};

static uint32_t sectors_29_160_t[] = {
	0x000000, 0x010000, 0x020000, 0x030000,
	0x040000, 0x050000, 0x060000, 0x070000,
	0x080000, 0x090000, 0x0A0000, 0x0B0000,
	0x0C0000, 0x0D0000, 0x0E0000, 0x0F0000,
	0x100000, 0x110000, 0x120000, 0x130000,
	0x140000, 0x150000, 0x160000, 0x170000,
	0x180000, 0x190000, 0x1A0000, 0x1B0000,
	0x1C0000, 0x1D0000, 0x1E0000, 0x1F0000,
	0x1F8000, 0x1FA000, 0x1FC000
};

static uint32_t sectors_29_160_b[] = {
	0x000000, 0x004000, 0x006000, 0x008000,
	0x010000, 0x020000, 0x030000, 0x040000,
	0x050000, 0x060000, 0x070000, 0x080000,
	0x090000, 0x0A0000, 0x0B0000, 0x0C0000,
	0x0D0000, 0x0E0000, 0x0F0000, 0x100000,
	0x110000, 0x120000, 0x130000, 0x140000,
	0x150000, 0x160000, 0x170000, 0x180000,
	0x190000, 0x1A0000, 0x1B0000, 0x1C0000,
	0x1D0000, 0x1E0000, 0x1F0000
};


/* Command unlock addrs */
#define CMD_UNLOCK_BM {ADDR_UNLOCK_1_BM, ADDR_UNLOCK_2_BM}
#define CMD_UNLOCK_WM {ADDR_UNLOCK_1_WM, ADDR_UNLOCK_2_WM}
#define CMD_UNLOCK_JEDEC {ADDR_UNLOCK_1_JEDEC, ADDR_UNLOCK_2_JEDEC}


/* Short flags */
#define FB_RD F_FLASH_READ
#define FB_PR F_FLASH_PROGRAM
#define FB_ER F_FLASH_ERASE_SECTOR | F_FLASH_ERASE_ALL | F_FLASH_ERASE_SUSPEND
#define FB_3V F_FLASH_LOGIC_3V
#define FB_5V F_FLASH_LOGIC_5V


static const bflash_dev_t bflash_devs[] =
{

	/* STMicroelectronics */
	{ "M29W800T",  0x20D7, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 1024, 1, 19, sectors_29_800_t,F_FLASH_DATAPOLLING_PM},
	{ "M29W800B",  0x205B, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 1024, 1, 19, sectors_29_800_b,F_FLASH_DATAPOLLING_PM},
	{ "M29W160BT", 0x20C4, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_t,F_FLASH_DATAPOLLING_PM},
	{ "M29W160BB", 0x2049, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_b,F_FLASH_DATAPOLLING_PM},

	/* AMD */
	{ "Am29LV800T",  0x01DA, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 1024, 1, 19, sectors_29_800_t,F_FLASH_DATAPOLLING_PM},
	{ "Am29LV800B",  0x015B, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 1024, 1, 19, sectors_29_800_b,F_FLASH_DATAPOLLING_PM},
	{ "Am29LV160DT", 0x01C4, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_t,F_FLASH_DATAPOLLING_PM},
	{ "Am29LV160DB", 0x0149, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_b,F_FLASH_DATAPOLLING_PM},
	{ "Am29F160DT",  0x01D2, (FB_RD | FB_PR | FB_ER | FB_5V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_t,F_FLASH_DATAPOLLING_PM},
	{ "Am29F160DB",  0x01D8, (FB_RD | FB_PR | FB_ER | FB_5V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_b,F_FLASH_DATAPOLLING_PM},

	/* Macronix */
	{ "MX29LV160T", 0xC2C4, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_t,F_FLASH_DATAPOLLING_PM},
	{ "MX29LV160B", 0xC249, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_b,F_FLASH_DATAPOLLING_PM},
	{ "MX29F1610",  0xC2F1, (FB_RD | FB_PR | FB_ER | FB_5V), CMD_UNLOCK_JEDEC, 2048, 128, 16, (uint32_t []) {
		0x000000, 0x020000, 0x040000, 0x060000,
		0x080000, 0x0A0000, 0x0C0000, 0x0E0000,
		0x100000, 0x120000, 0x140000, 0x160000,
		0x180000, 0x1A0000, 0x1C0000, 0x1E0000
	},F_FLASH_REGPOLLING_PM},
	{ "MX29F1610A", 0xC2FA, (FB_RD | FB_PR | FB_ER | FB_5V), CMD_UNLOCK_JEDEC, 2048, 128, 16, (uint32_t []) {
		0x000000, 0x020000, 0x040000, 0x060000,
		0x080000, 0x0A0000, 0x0C0000, 0x0E0000,
		0x100000, 0x120000, 0x140000, 0x160000,
		0x180000, 0x1A0000, 0x1C0000, 0x1E0000
	},F_FLASH_REGPOLLING_PM},
	{ "MX29F1615", 0xC26B, (FB_RD | FB_PR | FB_ER | FB_5V), CMD_UNLOCK_JEDEC, 2048, 128, 16, (uint32_t []) {
		0x000000, 0x020000, 0x040000, 0x060000,
		0x080000, 0x0A0000, 0x0C0000, 0x0E0000,
		0x100000, 0x120000, 0x140000, 0x160000,
		0x180000, 0x1A0000, 0x1C0000, 0x1E0000
	},F_FLASH_REGPOLLING_PM},
	{ "MX29F016",  0xC2AD, (FB_RD | FB_PR | FB_ER | FB_5V), CMD_UNLOCK_WM, 2048, 1, 32, (uint32_t []) {
		0x000000, 0x010000, 0x020000, 0x030000,
		0x040000, 0x050000, 0x060000, 0x070000,
		0x080000, 0x090000, 0x0A0000, 0x0B0000,
		0x0C0000, 0x0D0000, 0x0E0000, 0x0F0000,
		0x100000, 0x110000, 0x120000, 0x130000,
		0x140000, 0x150000, 0x160000, 0x170000,
		0x180000, 0x190000, 0x1A0000, 0x1B0000,
		0x1C0000, 0x1D0000, 0x1E0000, 0x1F0000
	},F_FLASH_DATAPOLLING_PM},
	{ "MX29F400", 0xC299, (FB_RD | FB_PR | FB_ER | FB_5V), CMD_UNLOCK_BM, 512, 1, 8, (uint32_t []) {
		0x000000, 0x010000, 0x020000, 0x030000,
		0x040000, 0x050000, 0x060000, 0x070000
	},F_FLASH_DATAPOLLING_PM},
	{ "MX29LV320T", 0xC2A7, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 4096, 1, 24, (uint32_t []) {
		0x000000, 0x010000, 0x020000, 0x030000,
		0x040000, 0x050000, 0x060000, 0x070000,
		0x080000, 0x090000, 0x0A0000, 0x0B0000,
		0x0C0000, 0x0D0000, 0x0E0000, 0x0F0000,
		0x100000, 0x110000, 0x120000, 0x130000,
		0x140000, 0x150000, 0x160000, 0x170000,
		0x180000, 0x190000, 0x1A0000, 0x1B0000,
		0x1C0000, 0x1D0000, 0x1E0000, 0x1F0000,
		0x200000, 0x210000, 0x220000, 0x230000,
		0x240000, 0x250000, 0x260000, 0x270000,
		0x280000, 0x290000, 0x2A0000, 0x2B0000,
		0x2C0000, 0x2D0000, 0x2E0000, 0x2F0000,
		0x300000, 0x310000, 0x320000, 0x330000,
		0x340000, 0x350000, 0x360000, 0x370000,
		0x380000, 0x390000, 0x3A0000, 0x3B0000,
		0x3C0000, 0x3D0000, 0x3E0000, 0x3F0000,
		0x3F2000, 0x3F4000, 0x3F6000, 0x3F8000,
		0x3FA000, 0x3FC000, 0x3FE000
	},F_FLASH_DATAPOLLING_PM},
	{ "MX29LV320B", 0xC2A8, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 4096, 1, 24, (uint32_t []) {
		0x000000, 0x002000, 0x004000, 0x006000,
		0x008000, 0x00A000, 0x00C000, 0x00E000,
		0x010000, 0x020000, 0x030000, 0x040000,
		0x050000, 0x060000, 0x070000, 0x080000,
		0x090000, 0x0A0000, 0x0B0000, 0x0C0000,
		0x0D0000, 0x0E0000, 0x0F0000, 0x100000,
		0x110000, 0x120000, 0x130000, 0x140000,
		0x150000, 0x160000, 0x170000, 0x180000,
		0x190000, 0x1A0000, 0x1B0000, 0x1C0000,
		0x1D0000, 0x1E0000, 0x1F0000, 0x200000,
		0x210000, 0x220000, 0x230000, 0x240000,
		0x250000, 0x260000, 0x270000, 0x280000,
		0x290000, 0x2A0000, 0x2B0000, 0x2C0000,
		0x2D0000, 0x2E0000, 0x2F0000, 0x300000,
		0x310000, 0x320000, 0x330000, 0x340000,
		0x350000, 0x360000, 0x370000, 0x380000,
		0x390000, 0x3A0000, 0x3B0000, 0x3C0000,
		0x3D0000, 0x3E0000, 0x3F0000
	},F_FLASH_DATAPOLLING_PM},
	{ "MX29L3211",  0xC2F9, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_JEDEC, 4096, 256, 32, (uint32_t []) {
		0x000000, 0x020000, 0x040000, 0x060000,
		0x080000, 0x0A0000, 0x0C0000, 0x0E0000,
		0x100000, 0x120000, 0x140000, 0x160000,
		0x180000, 0x1A0000, 0x1C0000, 0x1E0000,
		0x200000, 0x220000, 0x240000, 0x260000,
		0x280000, 0x2A0000, 0x2C0000, 0x2E0000,
		0x300000, 0x320000, 0x340000, 0x360000,
		0x380000, 0x3A0000, 0x3C0000, 0x3E0000
	},F_FLASH_REGPOLLING_PM},

	/* AMIC */
	{ "A29L160AT", 0x37C4, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_t,F_FLASH_DATAPOLLING_PM},
	{ "A29L160AB", 0x3749, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_b,F_FLASH_DATAPOLLING_PM},

	/* ESMT */
	{ "F49L160UA", 0x8CC4, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_t,F_FLASH_DATAPOLLING_PM},
	{ "F49L160BA", 0x8C49, (FB_RD | FB_PR | FB_ER | FB_3V), CMD_UNLOCK_BM, 2048, 1, 35, sectors_29_160_b,F_FLASH_DATAPOLLING_PM},

	/* Sega */
	{ "MPR-XXXXX", SEGA_FLASH_DEVICE_ID, (FB_RD | FB_3V | FB_5V), CMD_UNLOCK_BM, 2048, 1, 1, (uint32_t []) { 0 },F_FLASH_UNKNOWN_PM},

	/* Default entry */
	{ "Unknown", 0x0000, 0, {0, 0}, 0, 0, 0, (uint32_t []) { 0 },F_FLASH_UNKNOWN_PM}
};

/* Flash port address */
static volatile uint8_t *const flashport = (volatile uint8_t *)BIOS_FLASH_ADDR;

/* Accurate usec delay for JEDEC */
/* jfdn : I am very suspicious about this function. Seems a way slower than it should in my setup... To be checked */
static void jedec_delay(int usec) {

    timer_prime(TMU1, 1000000, 0);
    timer_clear(TMU1);
    timer_start(TMU1);

    while(usec--) {
    	while(!timer_clear(TMU1)) ;
    }

    timer_stop(TMU1);
}

static void delay(int usec) {

	if(usec)
	{
		timer_prime(TMU1, 1000000 / usec, 0);
		timer_clear(TMU1);
		timer_start(TMU1);

		while(!timer_clear(TMU1)) ;

		timer_stop(TMU1);
	}
}

/* Read a flash value */
#define bflash_read(addr) flashport[addr]

/* Determine if the flash memory is busy writing */
#define bflash_busy(addr) ((bflash_read(addr) & D6_MASK) != (bflash_read(addr) & D6_MASK))

/* We'll do this before sending a command */
#define send_unlock(dev)                           \
	flashport[dev->unlock[0]] = CMD_UNLOCK_DATA_1; \
	flashport[dev->unlock[1]] = CMD_UNLOCK_DATA_2

#define send_unlock_jedec(dev)                     \
	flashport[dev->unlock[0]] = CMD_UNLOCK_DATA_1; \
	jedec_delay(10);                               \
	flashport[dev->unlock[1]] = CMD_UNLOCK_DATA_2; \
	jedec_delay(10)


/* Send a command (including unlock) */
static void send_cmd(bflash_dev_t *dev, uint16_t cmd) {

	if(dev->unlock[0] == ADDR_UNLOCK_1_JEDEC) {

		switch(cmd) {
			case CMD_MANUFACTURER_UNLOCK_DATA:
				send_unlock_jedec(dev);
				flashport[dev->unlock[0]] = cmd;
				thd_sleep(10); // Same as jedec_delay(10000);
				break;
			case CMD_RESET_DATA:
				send_unlock_jedec(dev);
				flashport[dev->unlock[0]] = cmd;
				jedec_delay(40);
				break;
			case CMD_PROGRAM_UNLOCK_DATA:
				send_unlock(dev);
				flashport[dev->unlock[0]] = cmd;
				break;
			default:
				send_unlock_jedec(dev);
				flashport[dev->unlock[0]] = cmd;
				jedec_delay(10);
				break;
		}

	} else {
		send_unlock(dev);
		flashport[dev->unlock[0]] = cmd;
	}
}

static bflash_manufacturer_t *bflash_find_manufacturer(uint16_t mfr_id) {

	int i = 0;

	while (bflash_manufacturers[i].id != 0) {
		if (mfr_id == bflash_manufacturers[i].id)
			return (bflash_manufacturer_t *)&bflash_manufacturers[i];
		i++;
	}

	return NULL;
}

static bflash_dev_t *bflash_find_dev(uint16_t dev_id) {

	int i = 0;

	while (bflash_devs[i].id != 0) {
		if (dev_id == bflash_devs[i].id)
			return (bflash_dev_t *)&bflash_devs[i];
		i++;
	}

	return NULL;
}

/* Wait until the flash is ready, with timeout */
static int bflash_wait_ready(bflash_dev_t *dev, uint32_t addr, int timeout) {
	int wait = 0;

	if (timeout < 0) {
		timeout = -timeout;
		wait = 1;
	}
	while (timeout-- && bflash_busy(addr)) {
		if (wait)
			thd_sleep(100);
		else
			thd_pass();
	}
	if (timeout <= 0) {
		printf("bflash: Writing to flash timed out\n");
		return -1;
	}

	return 0;
}

/* Wait a flag from the flash, with timeout */
static int bflash_wait_flag(bflash_dev_t *dev, uint32_t addr, int timeout,uint8_t mask) {
	int wait = 0;

	if (timeout < 0) {
		timeout = -timeout;
		wait = 1;
	}

	while (timeout-- && !( bflash_read(0) & mask ) ) {
		if (wait)
			thd_sleep(10);
		else
			thd_pass();
	}

	if (timeout <= 0) {
		printf("bflash: Writing to flash timed out (mask : 0x%.2X)\n",mask);
		return -1;
	}

	return 0;
}

/* Write a single flash value, return -1 if we fail or timeout */
static int bflash_write_value(bflash_dev_t *dev, uint32_t addr, uint8_t value) {
	int irqState;

	switch(dev->prog_mode)
	{
		case F_FLASH_DATAPOLLING_PM:
			send_cmd(dev, CMD_PROGRAM_UNLOCK_DATA);
			flashport[addr] = value;

			if (bflash_wait_ready(dev, addr, 1000) < 0) {
				printf("bflash: Failed writing value to flash at 0x%08lx (0x%02x vs 0x%02x)\n",
					addr, flashport[addr], value);
				return -1;
			}
		break;

		case F_FLASH_REGPOLLING_PM:

			flashport[dev->unlock[0]] = CMD_UNLOCK_DATA_1;
			flashport[dev->unlock[1]] = CMD_UNLOCK_DATA_2;

			/* The following loop must not be interrupted !
			   The flash device flush its buffer after 100us without access. */

			irqState = irq_disable(); // Disable interrupts

			flashport[dev->unlock[0]] = CMD_PROGRAM_UNLOCK_DATA;

			flashport[addr] = value;

			irq_restore(irqState); // re-enable interrupts

			delay(250); // let's start the flash process (wait 100us min)

			if (bflash_wait_flag(dev, addr + dev->page_size, -800,D7_MASK) < 0) {

				send_cmd(dev, CMD_RESET_DATA);

				printf("bflash: Failed writing page to flash at 0x%08lx : timeout !\n",addr);
				return -1;
			}

			/* Fast CMD_RESET_DATA */
			flashport[dev->unlock[0]] = CMD_UNLOCK_DATA_1;
			delay(5);
			flashport[dev->unlock[1]] = CMD_UNLOCK_DATA_2;
			delay(5);
			flashport[dev->unlock[0]] = CMD_RESET_DATA;
			delay(5);

		break;
		default:
			return -2;
		break;

	}

	if (flashport[addr] != value) {
		printf("bflash: Failed writing value to flash at 0x%08lx (0x%02x vs 0x%02x)\n",
			addr, flashport[addr], value);
		return -1;
	}

	return 0;
}

/* Write a page of flash, return -1 if we fail or timeout */
static int bflash_write_page(bflash_dev_t *dev, uint32_t addr, uint8_t *data) {
	uint32_t irqState;
	uint32_t i;

	if(dev->page_size <= 1) {
		printf("bflash: The flash device doesn't support page program mode.\n");
		return -1;
	}

	switch(dev->prog_mode)
	{
		case F_FLASH_DATAPOLLING_PM:

			send_cmd(dev, CMD_PROGRAM_UNLOCK_DATA);

			for(i = 0; i < dev->page_size; i++) {
				flashport[addr + i] = data[i];
			}

			if (bflash_wait_ready(dev, addr + dev->page_size, -15000) < 0) {
				printf("bflash: Failed writing page to flash at 0x%08lx (0x%02x vs 0x%02x)\n",
					addr, flashport[addr + dev->page_size], data[dev->page_size - 1]);
				return -1;
			}

			if (flashport[addr + dev->page_size - 1] != data[dev->page_size - 1]) {
				printf("bflash: Failed writing page to flash at 0x%08lx (0x%02x vs 0x%02x)\n",
					addr, flashport[addr + dev->page_size], data[dev->page_size - 1]);
				return -1;
			}
		break;

		case F_FLASH_REGPOLLING_PM:

			flashport[dev->unlock[0]] = CMD_UNLOCK_DATA_1;
			flashport[dev->unlock[1]] = CMD_UNLOCK_DATA_2;

			/* The following loop must not be interrupted !
			   The flash device flush its buffer after 100us without access.*/

			irqState = irq_disable(); // Disable interrupts

			flashport[dev->unlock[0]] = CMD_PROGRAM_UNLOCK_DATA;

			for(i = 0; i < dev->page_size; i++) {
				flashport[addr + i] = data[i];
			}

			irq_restore(irqState); // re-enable interrupts

			delay(250); // let's start the flash process (wait 100us min)

			if (bflash_wait_flag(dev, addr + dev->page_size, -800,D7_MASK) < 0) {

				send_cmd(dev, CMD_RESET_DATA);

				printf("bflash: Failed writing page to flash at 0x%08lx : timeout !\n",addr);
				return -1;
			}

			/* Fast CMD_RESET_DATA */
			flashport[dev->unlock[0]] = CMD_UNLOCK_DATA_1;
			delay(5);
			flashport[dev->unlock[1]] = CMD_UNLOCK_DATA_2;
			delay(5);
			flashport[dev->unlock[0]] = CMD_RESET_DATA;
			delay(5);

			/* Check the whole page */
			for(i = 0; i < dev->page_size; i++) {
				if(flashport[addr + i] != data[i]){
					printf("bflash: Failed writing page to flash at 0x%08lx (0x%02x vs 0x%02x)\n",
						addr+i, flashport[addr + dev->page_size], data[dev->page_size - 1]);
					return -1;
				}
			}

		break;
		default:
			return -2;
		break;
	}

	return 0;
}

/* Write a buffer of data */
int bflash_write_data(bflash_dev_t *dev, uint32_t addr, void *data, uint32_t len) {
	uint8_t *db = (uint8_t *)data;
	uint32_t	i, cur_len = len, pos = 0;

	if(!(dev->flags & F_FLASH_PROGRAM)) {
		printf("bflash: The flash device doesn't support program mode.\n");
		return -1;
	}

	if(dev->page_size > 1) {

		while(cur_len >= dev->page_size) {

			pos = (len - cur_len);

			if (!(pos % 0x10000)) {
				printf("bflash: Writing page at 0x%08lx\n", addr + pos);
			}

			if (bflash_write_page(dev, addr + pos, db + pos) < 0) {
				printf("bflash: Aborting write page at 0x%08lx\n", addr + pos);
				return -1;
			}

			cur_len -= dev->page_size;
		}
	}

	for (i = 0; i < cur_len; i++) {

		if (!(i % 0x10000)) {
			printf("bflash: Writing value at 0x%08lx\n", i + addr);
		}

		if (bflash_write_value(dev, addr + i, db[i]) < 0) {
			printf("bflash: Aborting write value at 0x%08lx\n", i + addr);
			return -1;
		}
	}
	return 0;
}

/* Erase a sector of flash */
int bflash_erase_sector(bflash_dev_t *dev, uint32_t addr) {

	if(!(dev->flags & F_FLASH_ERASE_SECTOR)) {
		printf("bflash: The flash device doesn't support erase sectors.\n");
		return -1;
	}

	switch(dev->prog_mode)
	{
		case F_FLASH_DATAPOLLING_PM:

			send_cmd(dev, CMD_SECTOR_ERASE_UNLOCK_DATA);
			send_unlock(dev);
			flashport[addr] = CMD_SECTOR_ERASE_UNLOCK_DATA_2;
			if (bflash_wait_ready(dev, addr, -15000) < 0) {
				printf("bflash: Failed erasing flash sector at 0x%08lx (timeout...)\n", addr);
				return -1;
			}
		break;

		case F_FLASH_REGPOLLING_PM:

			send_cmd(dev, CMD_SECTOR_ERASE_UNLOCK_DATA);
			send_unlock(dev);
			flashport[addr] = CMD_SECTOR_ERASE_UNLOCK_DATA_2;

			if (bflash_wait_flag(dev, addr, -400,D7_MASK) < 0) {
				printf("bflash: Failed erasing flash sector at 0x%08lx (timeout...)\n", addr);

				send_cmd(dev, CMD_RESET_DATA);

				return -1;
			}

			send_cmd(dev, CMD_RESET_DATA);
		break;
		default:
			return -2;
		break;

	}

	if (flashport[addr] != 0xff) {
		printf("bflash: Failed erasing flash sector at 0x%08lx\n", addr);
		return -1;
	}

	return 0;
}

/* Reset and ask for manufacturer code */
static void bflash_get_id(bflash_dev_t *dev, uint16_t *mfr_id, uint16_t *dev_id) {
	send_cmd(dev, CMD_RESET_DATA);
	send_cmd(dev, CMD_MANUFACTURER_UNLOCK_DATA);

	*mfr_id = bflash_read(ADDR_MANUFACTURER);
	*dev_id = bflash_read(ADDR_DEVICE_ID) | (*mfr_id & 0xff) << 8;
}

/* Return 0 if detected supported flashchip */
int bflash_detect(bflash_manufacturer_t **mfr, bflash_dev_t **dev) {
	uint16_t mfr_id = 0, dev_id = 0;
	bflash_manufacturer_t *b_mfr = NULL;
	bflash_dev_t *b_dev = NULL;
	bflash_dev_t tmp_dev;
	uint8_t prev_mfrid,prev_devid;

	// To slowdown the rom access timings...
	// The default read/write speed is almost
	// the max eeprom read/write speed.
	// And the CS signal is not very clean due to the diode D501.
	//*((vuint32 *)0xA05F7484) = 0x1FF7; // SB_G1RWC - System ROM write access timing
	//*((vuint32 *)0xA05F7480) = 0x1FF7; // SB_G1RRC - System ROM read access timing
	// Commented - seems working fine at full speed now.

	memset(&tmp_dev, 0, sizeof(tmp_dev));
	tmp_dev.flags = F_FLASH_READ;
	tmp_dev.unlock[0] = ADDR_UNLOCK_1_BM;
	tmp_dev.unlock[1] = ADDR_UNLOCK_2_BM;

	/* Store current rom value. Used to detect
	   if the chip respond to the read id command */
	prev_mfrid = flashport[ADDR_MANUFACTURER];
	prev_devid = flashport[ADDR_DEVICE_ID];

	bflash_get_id(&tmp_dev, &mfr_id, &dev_id);

	if( ( ( prev_mfrid == ( mfr_id & 0xFF ) ) && ( prev_devid == ( dev_id & 0xFF ) ) )) {

		tmp_dev.unlock[0] = ADDR_UNLOCK_1_JEDEC;
		tmp_dev.unlock[1] = ADDR_UNLOCK_2_JEDEC;

		bflash_get_id(&tmp_dev, &mfr_id, &dev_id);

		if( ( prev_mfrid == ( mfr_id & 0xFF ) ) && ( prev_devid == ( dev_id & 0xFF ) ) ) {

			tmp_dev.unlock[0] = ADDR_UNLOCK_1_WM;
			tmp_dev.unlock[1] = ADDR_UNLOCK_2_WM;

			bflash_get_id(&tmp_dev, &mfr_id, &dev_id);
		}
	}

	send_cmd(&tmp_dev, CMD_RESET_DATA);

	b_mfr = bflash_find_manufacturer(mfr_id);
	b_dev = bflash_find_dev(dev_id);

	if(b_mfr == NULL && b_dev == NULL) {
		printf("bflash: Unknown manufacturer/device pair 0x%02x/0x%02x\n",
					(mfr_id & 0xff), (dev_id & 0xff));
		return -1;
	}

	if(b_mfr != NULL) {
		printf("bflash: %s flash detected [0x%04x]\n", b_mfr->name, b_mfr->id);
		if(mfr != NULL) {
			*mfr = b_mfr;
		}
	} else {
		printf("bflash: Uknown manufacturer flash detected [0x%04x]\n", mfr_id);
	}

	if(b_dev != NULL) {
		printf("bflash: Flash device is %s [0x%04x]\n", b_dev->name, b_dev->id);

		if(dev != NULL) {
			*dev = b_dev;

			if(b_dev->id != SEGA_FLASH_DEVICE_ID && tmp_dev.unlock[0] != b_dev->unlock[0]) {
				printf("bflash: Flash device detected with another commands than in database.\n"
							" Please send bug report about it (0x%04x/0x%04x)\n", tmp_dev.unlock[0], tmp_dev.unlock[1]);
			}
		}
	} else {
		printf("bflash: Unknown flash device 0x%04x\n", dev_id);
		return -1;
	}

	return 0;
}

#endif

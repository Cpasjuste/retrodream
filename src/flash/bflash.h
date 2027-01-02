//
// Driver of the bios flash chip, by SWAT (http://www.dc-swat.ru) and jfdelnero
//
// From DreamShell (https://github.com/DC-SWAT/DreamShell, modules/bflash, version 1.6.1): only what is used to write a
// bios, see biosflash.cpp. The code which talks to the chip is not modified.
// License of this file: PolyForm Noncommercial 1.0.0 <https://polyformproject.org/licenses/noncommercial/1.0.0>
// Copyright (c) 2009-2014, 2025 SWAT
//

#ifndef RETRODREAM_BFLASH_H
#define RETRODREAM_BFLASH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Supported flash chips:
 *
	AMD
		Am29LV800T      1024 KB 3V
		Am29LV800B      1024 KB 3V
		Am29LV160DT     2048 KB 3V
		Am29LV160DB     2048 KB 3V
		Am29F160DT      2048 KB 5V
		Am29F160DB      2048 KB 5V

	STMicroelectronics
		M29W800T		1024 KB	3V
		M29W800B		1024 KB	3V
		M29W160BT		2048 KB	3V
		M29W160BB		2048 KB	3V

	Macronix
		MX29F400		512  KB	5V
		MX29F1610		2048 KB	5V
		MX29F016		2048 KB	5V
		MX29LV160T		2048 KB	3V
		MX29LV160B		2048 KB	3V
		MX29LV320T		4096 KB	3V
		MX29LV320B		4096 KB	3V
		MX29L3211		4096 KB	3V

	AMIC
		A29L160AT		2048 KB	3V
		A29L160AB		2048 KB	3V

	ESMT
		F49L160UA		2048 KB	3V
		F49L160BA		2048 KB	3V

	Sega
		MPR-XXXXX		2048 KB	3V,5V	(detect and read only)
 */

/* Flash chip base address */
#define BIOS_FLASH_ADDR        0xa0000000

/* Flash chip features flags */
#define F_FLASH_READ           0x0001
#define F_FLASH_PROGRAM        0x0002
#define F_FLASH_SLEEP          0x0004
#define F_FLASH_ABORT          0x0008

#define F_FLASH_ERASE_SECTOR   0x0020
#define F_FLASH_ERASE_ALL      0x0040
#define F_FLASH_ERASE_SUSPEND  0x0080

#define F_FLASH_LOGIC_3V       0x0200
#define F_FLASH_LOGIC_5V       0x0400

/* Flash chip programming algorithm flags */
#define F_FLASH_UNKNOWN_PM        0x0000
#define F_FLASH_DATAPOLLING_PM    0x0001
#define F_FLASH_REGPOLLING_PM     0x0002

/* Flash chip manufacturer info */
typedef struct bflash_manufacturer {
	char *name;
	uint16_t id;
} bflash_manufacturer_t;

/* Flash chip device info */
typedef struct bflash_dev {
	char *name;
	uint16_t id;
	uint16_t flags;
	uint16_t unlock[2];
	uint16_t size; 			/* KBytes */
	uint16_t page_size;		/* Bytes  */
	uint16_t sec_count;
	uint32_t *sectors;
	uint16_t prog_mode;
} bflash_dev_t;

/* Return 0 if detected supported flash chip */
int bflash_detect(bflash_manufacturer_t **mfr, bflash_dev_t **dev);

/* Erase a sector of flash */
int bflash_erase_sector(bflash_dev_t *dev, uint32_t addr);

/* Write a buffer of data */
int bflash_write_data(bflash_dev_t *dev, uint32_t addr, void *data, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif //RETRODREAM_BFLASH_H

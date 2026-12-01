// SPDX-License-Identifier: GPL-2.0

/*
 * based on ideas and fragents from
 *  drivers/char/mem.c
 *  drivers/gnss/core.c
 *  arch/arm/common/locomo.c
 *
 *  Copyright (C) 2022-26, H. Nikolaus Schaller
 *
 */

#ifndef _RETRODE3_SLOT_H
#define _RETRODE3_SLOT_H

#include <linux/atomic.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/export.h>
#include <linux/fs.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio/driver.h>
#include <linux/init.h>
#include <linux/input.h>
#include <linux/leds.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/ptrace.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/uio.h>
#include "retrode3_adapter_mode.h"


/* special mode constants - should be exported as ABI to user-space */

#define MODE_SIMPLE_BUS	MD_ROM	// default read/write with just CE, RD/WR0/WR8

#define MD_ROM		0
#define MD_P10		1	// 10 toggle pulses on CLK
#define MD_P1		2	// 1 toggle pulses on CLK
#define MD_TIME		3	// read/write with TIME impulse
#define MD_FLASH	unused 0x04 unused
#define MD_ENSRAM	5	// write D0 with TIME impulse (address ignored) without WE - switches to FRAM mode
#define MD_EEPMODE	6
#define MD_SRAM_LATCH	7	// ordinary SRAM mapper write at A130F1, no FRAM read mode
#define MD_SRAM_WRITE	8	// bounded SRAM data write, requires same-open latch

#define SNES_REGULAR	MODE_SIMPLE_BUS
#define SNES_HIROM	9
#define SNES_SRAM_LO	30	// standard SRAM, /CS asserted
#define SNES_SRAM_HI	31	// standard SRAM, /CS inactive

// for NES address mapping: https://www.nesdev.org/wiki/CPU_memory_map

// can we simplify this? E.g. make the distinction between ROM (PRG) and RAM depend on address?
// so that /dev/slot mimicks the CPU_memory_map?

#define NES_PRG		10	// CPU d0..d7	ROM $8000-$ffff
#define NES_CHR		11	// PPU d8..d15	ROM
#define NES_CHR_M2	12	// PPU d8..d15	?
#define NES_MMC5_SRAM	13	// CPU d0..d7	special RAM? $0000-$07ff
#define NES_REG		14	// PPU d8..d15	PPU registers? $2000-$2007
#define NES_RAM		15	// PPU d8..d15	internal RAM? $0000-$07ff
#define NES_WRAM	16	// PPU d8..d15?	Cartridge RAM  $6000-$7fff
#define NES_PRG_PULSE	17	// CPU ROM read / mapper write with M2 pulse train
#define NES_CHR_PULSE	18	// PPU ROM read with M2 pulse train
#define NES_ADDR_STROBE	19	// mapper 59 address-only write, M2 high

/* one slot */

struct retrode3_controller {
	struct input_dev *input;
	u32 data_offset;	// 0 or 8
	u64 last_state;
	int state_valid;
};

// this is a little similar to struct spi_device
struct retrode3_slot {
	struct device dev;
	struct retrode3_bus *bus;	// backpointer to bus
	struct gpio_desc *ce;	// slot enable
	struct gpio_desc *cd;	// slot detect
	struct led_trigger *status_led_trigger;	// optional LED-class trigger
	char status_led_trigger_name[48];
	struct gpio_desc *power;	// power control (optional)
	struct delayed_work work;
	int cd_state;
	atomic_t cd_epoch; /* invalidates per-open Flash identity on cartridge transitions */
	u32 addr_width;
	u32 bus_width;
// nur für Spezialisierung auf memory-slot
	struct cdev cdev;	// the /dev/slot character device
	int id;			// slot id
	bool is_controller;	// controller devices have no cdev
// nur für Spezialisierung auf controller-slot
	struct retrode3_controller controllers[4];
// nur für MD und FRAM
	bool fram_mode;		// FRAM mode (SONIC3) has been activated through MD_MODE_ENSRAM
	bool sram_mode;		// ordinary SRAM latch state (software tracking)
	u32 sram_latch_epoch;	// invalidate write authority on every mapper command
};

/* Each open slot FD gets its own Flash identity authorization.
 * The validated chip cannot be reused by a different opener, and
 * a cartridge-detect transition revokes it. */
struct retrode3_file_context {
	struct retrode3_slot *slot;
	bool gbx_profile;
	bool flash_identified;
	int flash_cd_epoch;
	int cart_cd_epoch; /* invalidate scoped NES/MD handles on detected removal */
	bool sram_latch_owned;
	u32 sram_latch_epoch;
};

/* retrode3 bus client match table */

#define RETRODE3_NAME_SIZE	20
#define RETRODE3_MODULE_PREFIX	"retrode3:"

struct retrode3_device_id {
	char name[RETRODE3_NAME_SIZE];
	kernel_ulong_t driver_data;	/* Data private to the driver */
};

// this is a little similar to struct spi_driver
struct retrode3_driver {
	const struct retrode3_device_id *id_table;
	int			(*probe)(struct retrode3_slot *slot);
	void			(*remove)(struct retrode3_slot *slot);
	void			(*shutdown)(struct retrode3_slot *slot);
	struct device_driver	driver;
};

extern int retrode3_register_driver(struct module *owner, struct retrode3_driver *sdrv);

static inline void retrode3_unregister_driver(struct retrode3_driver *drv)
{
	if (drv)
		driver_unregister(&drv->driver);
}

#define retrode3_register_driver(driver) \
	__retrode3_register_driver(THIS_MODULE, driver)
#define module_retrode3_driver(__retrode3_driver) \
	module_driver(__retrode3_driver, retrode3_register_driver, \
			retrode3_unregister_driver)

/* cart select */

// switch power for this slot
static int get_slot_power_mV(struct retrode3_slot *slot);
static int set_slot_power_mV(struct retrode3_slot *slot, int mV);

// select this slot on the bus (mutually exclusive!)
// FIXME: ein Slot kennt seinen bus! - aber was mit SLOT==NULL?
static int is_selected(struct retrode3_slot *slot);
static void select_slot(struct retrode3_bus *bus, struct retrode3_slot *slot);

// update cart-detect
static void retrode3_update_cd(struct retrode3_slot *slot);

// cart detect polling worker
static void retrode3_cd_work(struct work_struct *work);

// show cart detect sense status
static ssize_t sense_show(struct device *dev, struct device_attribute *attr,
				char *buf);

int retrode3_probe_slot(struct retrode3_slot *slot, struct device_node *child);
int retrode3_probe_controller(struct retrode3_slot *slot, struct device_node*child);

#endif

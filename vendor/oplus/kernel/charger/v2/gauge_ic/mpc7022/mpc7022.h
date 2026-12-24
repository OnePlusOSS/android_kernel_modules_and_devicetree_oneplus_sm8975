/* SPDX-License-Identifier: GPL-2.0-only  */
/*
 * Copyright (C) 2026-2026 Oplus. All rights reserved.
 *
 * MPC7022 SBS command addresses and struct mpc7022_regs layout (reg_map cache schema).
 */

#ifndef __MPC7022_H__
#define __MPC7022_H__

#include <linux/types.h>

/* mpc7022 SBS commands, sec 13.1 */
#define MPC7022_REG_TEMP				0x06
#define MPC7022_REG_VOLT				0x08
#define MPC7022_REG_FLAGS				0x0A
#define MPC7022_REG_TI					0x0C
#define MPC7022_REG_RM					0x10
#define MPC7022_REG_FCC					0x12
#define MPC7022_REG_AI					0x14
#define MPC7022_REG_CC					0x2A
#define MPC7022_REG_SOC					0x2C
#define MPC7022_REG_SOH					0x2E
#define MPC7022_REG_SOC_CENTI				0x34

struct mpc7022_sbs_regs {
	s16 temperature;			/* 0x06 */
	u16 voltage;				/* 0x08 */
	u16 battery_status;			/* 0x0A */
	s16 instant_current;			/* 0x0C, */
	u16 remaining_capacity;			/* 0x10 */
	u16 full_charge_capacity;		/* 0x12 */
	s16 average_current;			/* 0x14 */
	u16 cycle_count;			/* 0x2A */
	u16 relative_state_of_charge;		/* 0x2C */
	u16 state_of_health;			/* 0x2E */
	u16 relative_state_of_charge_x100;	/* 0x34 */
};

#include "mpc7022_mac.h"

struct mpc7022_regs {
	struct mpc7022_sbs_regs sbs;
	struct mpc7022_mac_regs mac;
};

#endif /* __MPC7022_H__ */

/* SPDX-License-Identifier: GPL-2.0-only  */
/*
 * Copyright (C) 2018-2022 Oplus. All rights reserved.
 */

#ifndef __OPLUS_MPC7022_H__
#define __OPLUS_MPC7022_H__

#include <linux/bitops.h>

#include "mpc7022/mpc7022.h"

#define MPC7022_BLOCK_SIZE			32

#define MPC7022_I2C_ADDR			0x55
#define MPC7022_DATA_FLASH_BLOCK		0x3E
#define MPC7022_DEFAULT_CIS_CURR_THR		20	/* mA, vs CIS_Data2 ISCCurrent */
#define MPC7022_I2C_TRY_COUNT			7

#define MPC7022_EXTEND_FRAME_SIZE		36
#define MPC7022_EXTEND_ADDR_SIZE		2
#define MPC7022_EXTEND_META_SIZE		2
#define MPC7022_EXTEND_CMD_OFF			0
#define MPC7022_EXTEND_DATA_OFF			2
#define MPC7022_EXTEND_CHECKSUM_OFF		34
#define MPC7022_EXTEND_LEN_OFF			35

/* extend write flags, align with future DTS DIRECT_WRITE / readback */
#define MPC7022_EXT_WR_DIRECT			BIT(0)
#define MPC7022_EXT_WR_READBACK			BIT(1)

#define ZERO_DEGREE_CELSIUS_IN_TENTH_KELVIN	(-2731)

#endif /* __OPLUS_MPC7022_H__ */

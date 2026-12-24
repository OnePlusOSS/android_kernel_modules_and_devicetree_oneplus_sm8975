/******************************************************************************
** File: - oplus_tfa9865_reg.h
**
** Copyright (C), 2022-2024, OPLUS Mobile Comm Corp., Ltd
**
** Description:
**     Implementation of tfa98xx reg error or speaker r0 or f0 error feedback.
**
** Version: 1.0
** --------------------------- Revision History: ------------------------------
**      <author>                                       <date>                  <desc>
*******************************************************************************/

#ifndef OPLUS_TFA9865_REG_H
#define OPLUS_TFA9865_REG_H

#define TFA9865_SYS_CONTROL0		0x00
#define TFA9865_SYS_CONTROL1		0x01
#define TFA9865_SYS_CONTROL2		0x02
#define TFA9865_CLOCK_CONTROL		0x04

/*
 * SYS_CONTROL0.AMPE (bit3): host control, not a status flag.
 * 0 = tristate / amp requested off; 1 = amplifier switching/active.
 * DS Table 8-2: Operating requires AMPE=1. DS §8.3.5: host writes AMPE=0
 * to finish mute; manager then stops analog blocks and internal clocks.
 */
#define TFA9865_SYS_CONTROL0_AMPE_POS	3
#define TFA9865_SYS_CONTROL0_AMPE_MASK	(0x1 << (TFA9865_SYS_CONTROL0_AMPE_POS))

#define TFA9865_STATUS_FLAGS0		0x10
#define TFA9865_STATUS_FLAGS1		0x11
#define TFA9865_STATUS_FLAGS2		0x12
#define TFA9865_STATUS_FLAGS3		0x13
#define TFA9865_BATTERY_VOLTAGE		0x15
#define TFA9865_TEMPERATURE			0x16
#define TFA9865_INTERRUPT_OUT_REG		0x40

/* INTERRUPT_OUT_REG (0x40) sticky interrupt status bits */
#define TFA9865_REG40_ISTBSTOC_BIT		(1 << 1)  /* DCDC/Booster OCP */
#define TFA9865_REG40_ISTOCPR_BIT		(1 << 3)  /* Amplifier OCP */
#define TFA9865_REG40_ISTUVDS_BIT		(1 << 4)  /* UVP / VbatLow */

/* INTERRUPT_OUT (0x40) — mask/expect for check_info, normal = no sticky irq */
#define TFA9865_INTERRUPT_OUT_MASK (\
	TFA9865_REG40_ISTBSTOC_BIT | \
	TFA9865_REG40_ISTOCPR_BIT  | \
	TFA9865_REG40_ISTUVDS_BIT)

#define TFA9865_INTERRUPT_OUT_EXPECT_VALUE	0

/* Over Temperature */
#define TFA9865_STATUS_FLAGS0_OTP_POS 1
#define TFA9865_STATUS_FLAGS0_OTP_VAL 1
#define TFA9865_STATUS_FLAGS0_OTP_MASK (0x1 << (TFA9865_STATUS_FLAGS0_OTP_POS))

/* UVP */
#define TFA9865_STATUS_FLAGS0_UVP_POS 2
#define TFA9865_STATUS_FLAGS0_UVP_VAL 1
#define TFA9865_STATUS_FLAGS0_UVP_MASK (0x1 << (TFA9865_STATUS_FLAGS0_UVP_POS))

/* OVP */
#define TFA9865_STATUS_FLAGS0_OVP_POS 3
#define TFA9865_STATUS_FLAGS0_OVP_VAL 1
#define TFA9865_STATUS_FLAGS0_OVP_MASK (0x1 << (TFA9865_STATUS_FLAGS0_OVP_POS))

/* Over Current */
#define TFA9865_STATUS_FLAGS0_OCP_POS 4
#define TFA9865_STATUS_FLAGS0_OCP_VAL 0
#define TFA9865_STATUS_FLAGS0_OCP_MASK (0x1 << (TFA9865_STATUS_FLAGS0_OCP_POS))

#define TFA9865_STATUS_FLAGS0_MASK (\
	TFA9865_STATUS_FLAGS0_OTP_MASK |\
	TFA9865_STATUS_FLAGS0_UVP_MASK |\
	TFA9865_STATUS_FLAGS0_OVP_MASK |\
	TFA9865_STATUS_FLAGS0_OCP_MASK)

#define TFA9865_STATUS_FLAGS0_EXPECT_VALUE (\
	(TFA9865_STATUS_FLAGS0_OTP_VAL << TFA9865_STATUS_FLAGS0_OTP_POS) |\
	(TFA9865_STATUS_FLAGS0_UVP_VAL << TFA9865_STATUS_FLAGS0_UVP_POS) |\
	(TFA9865_STATUS_FLAGS0_OVP_VAL << TFA9865_STATUS_FLAGS0_OVP_POS) |\
	(TFA9865_STATUS_FLAGS0_OCP_VAL << TFA9865_STATUS_FLAGS0_OCP_POS))

/* TFA9865_STATUS_FLAGS1 */
/*
 * CLKS (bit0) is a live flag: 1 = clocks stable (OK), 0 = unstable.
 * DS Table 8-3: CLKS=1 from PLL-enable through Mute-and-disable; CLKS=0
 * in Power-down / Load-I2C. After AMPE=0 (or I2S removed) CLKS dropping
 * to 0 is the shutdown path, not a mid-playback fault. Do not report
 * UnstableClk unless AMPE is still 1 (see tfa986x_err_report).
 */
#define TFA9865_STATUS_FLAGS1_CLKS_POS 0
#define TFA9865_STATUS_FLAGS1_CLKS_VAL 1
#define TFA9865_STATUS_FLAGS1_CLKS_MASK (0x1 << (TFA9865_STATUS_FLAGS1_CLKS_POS))

#define TFA9865_STATUS_FLAGS1_CLIPS_POS 12
#define TFA9865_STATUS_FLAGS1_CLIPS_VAL 0
#define TFA9865_STATUS_FLAGS1_CLIPS_MASK (0x1 << (TFA9865_STATUS_FLAGS1_CLIPS_POS))

#define TFA9865_STATUS_FLAGS1_MASK (\
	TFA9865_STATUS_FLAGS1_CLKS_MASK |\
	TFA9865_STATUS_FLAGS1_CLIPS_MASK)

#define TFA9865_STATUS_FLAGS1_EXPECT_VALUE (\
	(TFA9865_STATUS_FLAGS1_CLKS_VAL << TFA9865_STATUS_FLAGS1_CLKS_POS) |\
	(TFA9865_STATUS_FLAGS1_CLIPS_VAL << TFA9865_STATUS_FLAGS1_CLIPS_POS))

/* TFA9865_STATUS_FLAGS3 — QPFAIL (QPUMP fail, sticky clear-on-write-1 to bit1) */
#define TFA9865_STATUS_FLAGS3_QPFAIL_POS	1
#define TFA9865_STATUS_FLAGS3_QPFAIL_VAL	0
#define TFA9865_STATUS_FLAGS3_QPFAIL_MASK	(0x1 << (TFA9865_STATUS_FLAGS3_QPFAIL_POS))

#define TFA9865_STATUS_FLAGS3_MASK		(TFA9865_STATUS_FLAGS3_QPFAIL_MASK)
#define TFA9865_STATUS_FLAGS3_EXPECT_VALUE	\
	((TFA9865_STATUS_FLAGS3_QPFAIL_VAL) << (TFA9865_STATUS_FLAGS3_QPFAIL_POS))

#endif /* OPLUS_TFA9865_REG_H */


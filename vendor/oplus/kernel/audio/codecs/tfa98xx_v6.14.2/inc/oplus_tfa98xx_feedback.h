/******************************************************************************
** File: - oplus_tfa98xx_feedback.h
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
#ifndef OPLUS_TFA98XX_FEEDBACK_H
#define OPLUS_TFA98XX_FEEDBACK_H

#define pr_fmt(fmt) "%s(): " fmt, __func__

#include "oplus_tfa9865_reg.h"

#define TFA98XX_STATUS_FLAGS0 0x10
#define TFA98XX_STATUS_FLAGS1 0x11
#define TFA98XX_STATUS_FLAGS2 0x12
#define TFA98XX_STATUS_FLAGS3 0x13
#define TFA98XX_STATUS_FLAGS4 0x14

#define MAX_STATUS_REG_CHECKED_COUNT (4)

struct oplus_tfa98xx_check_info {
	int device_revision;
	int reg_checked_count;
	int reg_checked_addr[MAX_STATUS_REG_CHECKED_COUNT];
	int reg_checked_mask[MAX_STATUS_REG_CHECKED_COUNT];
	int expected_value[MAX_STATUS_REG_CHECKED_COUNT];
};

int is_tfa_id_valid(struct tfa98xx *tfa98xx);
inline bool is_param_valid(struct tfa98xx *tfa98xx);
static int tfa98xx_check_status_reg(struct tfa98xx *tfa98xx);
static int tfa98xx_set_check_feedback(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol);
static int tfa98xx_get_check_feedback(struct snd_kcontrol *kcontrol,
						struct snd_ctl_elem_value *ucontrol);
static int tfa98xx_set_bypass_feedback(struct snd_kcontrol *kcontrol,
				   struct snd_ctl_elem_value *ucontrol);
static int tfa98xx_get_bypass_feedback(struct snd_kcontrol *kcontrol,
						struct snd_ctl_elem_value *ucontrol);
static int tfa98xx_get_vbatlow_cnt(struct snd_kcontrol *kcontrol,
						struct snd_ctl_elem_value *ucontrol);
static int tfa98xx_cmd_set(struct tfa98xx *tfa98xx,
	int8_t *pbuf, int16_t size);
static int tfa98xx_get_lib_version(struct tfa98xx *tfa98xx,
	unsigned int *pversion);
static int tfa98xx_check_new_lib(struct tfa98xx *tfa98xx);
static int tfa98xx_get_speaker_status(struct tfa98xx *tfa98xx,
	uint32_t algo_flag);
static int tfa98xx_set_ready_cmd(struct tfa98xx *tfa98xx, uint32_t algo_flag);
static int tfa98xx_get_result(struct tfa98xx *tfa98xx,
	uint8_t *pbuf, int len, uint32_t algo_flag);
void tfa98xx_check_f0(uint32_t f0, int ch);
void tfa98xx_check_re(uint32_t re, int ch);
static int tfa98xx_check_result(uint8_t *pdata, uint32_t algo_flag);
static void tfa98xx_check_work(struct work_struct *work);
void oplus_tfa98xx_record_r0_f0_range(int r0_cal, int32_t f0_cal, int dev_idx);
void oplus_tfa98xx_check_reg(struct tfa98xx *tfa98xx);
void oplus_tfa98xx_queue_check_work(struct tfa98xx *tfa98xx);
void oplus_tfa98xx_exit_check_work(struct tfa98xx *tfa98xx);
void oplus_tfa98xx_feedback_init(struct tfa98xx *tfa98xx,
		struct list_head *dev_list, struct mutex *lock, int count);
int oplus_need_check_calib_values(void);
void oplus_tfa98xx_clear_check_flag(void);
#endif /* OPLUS_TFA98XX_FEEDBACK_H */


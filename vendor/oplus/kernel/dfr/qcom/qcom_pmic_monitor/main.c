// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 */
#include <linux/kobject.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/err.h>
#include <linux/module.h>
#include "oplus_pmic_info.h"

extern bool oplus_ocp_device;

/**************** PMIC GEN2 Begin ****************/
/**********************************************/
static ssize_t pmic_history_magic_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
    char page[16] = {0};
    int len = 0;
	struct PMICHistoryKernelStruct *pmic_history_ptr = NULL;

	pmic_history_ptr = (struct PMICHistoryKernelStruct *)get_pmic_history();
	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 16-len, "NULL\n");
	} else {
		len += snprintf(&page[len], 16-len, "%s\n",pmic_history_ptr->pmic_magic);
	}
    memcpy(buf,page,len);
	return len;
}
pmic_info_attr_ro(pmic_history_magic);

/**********************************************/

/**********************************************/
static ssize_t pmic_history_count_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
    char page[16] = {0};
    int len = 0;
	struct PMICHistoryKernelStruct *pmic_history_ptr = NULL;

	pmic_history_ptr = (struct PMICHistoryKernelStruct *)get_pmic_history();
	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 16-len, "NULL\n");
	} else {
		len += snprintf(&page[len], 16-len, "%llu\n", pmic_history_ptr->log_count);
	}
    memcpy(buf,page,len);
	return len;
}
pmic_info_attr_ro(pmic_history_count);

/**********************************************/
static char * const pon_poff_reason_str[] = {
	[0] = "POWER OFF by N/A 0 ",
	[1] = "POWER OFF by N/A 1 ",
	[2] = "POWER OFF by RAW_XVDD_RB_OCCURED ",
	[3] = "POWER OFF by RAW_DVDD_RB_OCCURED ",
	[4] = "POWER OFF by IMMEDIATE_XVDD_SHUTDOWN ",
	[5] = "POWER OFF by S3_RESET ",
	[6] = "POWER OFF by FAULT_SEQ ",
	[7] = "POWER OFF by POFF_SEQ ",
};

static char * const pon_poff_reason1_str[] = {
	[0] = ":SOFT (Software)",
	[1] = ":PS_HOLD (PS_HOLD/MSM Controlled Shutdown)",
	[2] = ":PMIC_WD (PMIC Watchdog)",
	[3] = ":GP1 (Keypad_Reset1)",
	[4] = ":GP2 (Keypad_Reset2)",
	[5] = ":KPDPWR_AND_RESIN (Power Key and Reset Line)",
	[6] = ":RESIN_N (Reset Line/Volume Down Key)",
	[7] = ":KPDPWR_N (Long Power Key Hold)",
};

static char * const pon_fault_reason_str[] = {
	[0] = ":GP_FAULT0",
	[1] = ":GP_FAULT1",
	[2] = ":GP_FAULT2",
	[3] = ":GP_FAULT3",
	[4] = ":MBG_FAULT",
	[5] = ":OVLO",
	[6] = ":UVLO",
	[7] = ":AVDD_RB",
	[8] = ":N/A 8",
	[9] = ":N/A 9",
	[10] = ":N/A 10",
	[11] = ":FAULT_N",
	[12] = ":PBS_WATCHDOG_TO",
	[13] = ":PBS_NACK",
	[14] = ":RESTART_PON",
	[15] = ":OTST3",
};

static char * const pon_s3_reset_reason[] = {
	[0] = ":N/A 0",
	[1] = ":N/A 1",
	[2] = ":N/A 2",
	[3] = ":N/A 3",
	[4] = ":FAULT_N",
	[5] = ":PBS_WATCHDOG_TO",
	[6] = ":PBS_NACK",
	[7] = ":KPDPWR_ANDOR_RESIN",
};

static char * const unknow_reason_str = ":UNKNOW REASON";
static char * const no_L2_reason_str = ":don't have L2 reason";

static const char *decode_l2_reason_str(u8 index, u8 max_index,
                                        char *const *reason_table) {
  if (index > 0 && index <= max_index)
    return reason_table[index - 1];

  return unknow_reason_str;
}

static void decode_poff_reason_gen2(const struct PMICRecordKernelStruct *record,
				    u8 pmic_device_index,
				    u8 *l1_poff_index,
				    u8 *l2_poff_index,
				    const char **l1_str_ptr,
				    const char **l2_str_ptr)
{
	struct PMICRegKernelStruct reason = record->pmic_pon_poff_reason[pmic_device_index];

	*l1_poff_index = ffs(reason.PON_OFF_REASON);
	*l2_poff_index = 0;
	*l1_str_ptr = unknow_reason_str;
	*l2_str_ptr = unknow_reason_str;

	switch (*l1_poff_index) {
	case INDEX_RAW_XVDD_RB_OCCURED:
	case INDEX_RAW_DVDD_RB_OCCURED:
	case INDEX_IMMEDIATE_XVDD_SHUTDOWN:
		*l1_str_ptr = pon_poff_reason_str[*l1_poff_index - 1];
		*l2_str_ptr = no_L2_reason_str;
		break;
	case INDEX_S3_RESET:
		*l1_str_ptr = pon_poff_reason_str[*l1_poff_index - 1];
		*l2_poff_index = ffs(reason.PON_S3_RESET_REASON);
		*l2_str_ptr = decode_l2_reason_str(*l2_poff_index,
						   ARRAY_SIZE(pon_s3_reset_reason),
						   pon_s3_reset_reason);
		break;
	case INDEX_FAULT_SEQ:
		*l1_str_ptr = pon_poff_reason_str[*l1_poff_index - 1];
		*l2_poff_index = ffs((reason.PON_FAULT_REASON1 << 8) |
				     reason.PON_FAULT_REASON2);
		*l2_str_ptr = decode_l2_reason_str(*l2_poff_index,
						   ARRAY_SIZE(pon_fault_reason_str),
						   pon_fault_reason_str);
		break;
	case INDEX_POFF_SEQ:
		*l1_str_ptr = pon_poff_reason_str[*l1_poff_index - 1];
		*l2_poff_index = ffs(reason.PON_POFF_REASON1);
		*l2_str_ptr = decode_l2_reason_str(*l2_poff_index,
						   ARRAY_SIZE(pon_poff_reason1_str),
						   pon_poff_reason1_str);
		break;
	default:
		*l1_poff_index = 0;
		break;
	}
}

static ssize_t poff_reason_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf) {
	char page[512] = {0};
    int len = 0;
	u8  L1_poff_index=0,L2_poff_index=0;
	const char *L1_str_ptr = unknow_reason_str;
	const char *L2_str_ptr = unknow_reason_str;
	struct PMICHistoryKernelStruct *pmic_history_ptr = NULL;
	struct PMICRecordKernelStruct pmic_first_record;
	u8 pmic_device_index=0;
	u64 pmic_history_count=0;

	pmic_history_ptr = (struct PMICHistoryKernelStruct *)get_pmic_history();

	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len],512-len, "PMIC|0|0x00|0x0000|NULL\n");
		memcpy(buf,page,len);
		return len;
	}

	pmic_first_record = pmic_history_ptr->pmic_record[0];
	pmic_history_count = pmic_history_ptr->log_count;

	for (pmic_device_index = 0;pmic_device_index<8;pmic_device_index++) {
		if (DATA_VALID_FLAG != pmic_first_record.pmic_pon_poff_reason[pmic_device_index].data_is_valid) {
			continue;
		}

		decode_poff_reason_gen2(&pmic_first_record, pmic_device_index,
					&L1_poff_index, &L2_poff_index,
					&L1_str_ptr, &L2_str_ptr);

		len += snprintf(&page[len], 512-len, "PMIC|%d|0x%02X|0x%04X|%s %s (1/%llu)\n",
						pmic_device_index,
						L1_poff_index==0?0:0x1<<(L1_poff_index-1),
						L2_poff_index==0?0:0x1<<(L2_poff_index-1),
						L1_str_ptr,
						L2_str_ptr,
						pmic_history_count);
	}

	memcpy(buf,page,len);
	return len;

}
pmic_info_attr_ro(poff_reason);
/**********************************************/

/**********************************************/
static char * const pon_pon_reason1_str[] = {
	[0] = "POWER ON by HARD_RESET",
	[1] = "POWER ON by SMPL",
	[2] = "POWER ON by RTC",
	[3] = "POWER ON by DC_CHG",
	[4] = "POWER ON by USB_CHG",
	[5] = "POWER ON by PON1",
	[6] = "POWER ON by CBLPWR_N",
	[7] = "POWER ON by KPDPWR_N",
};

static char * const pon_warm_reset_reason1_str[] = {
	[0] = ":SOFT",
	[1] = ":PS_HOLD",
	[2] = ":PMIC_WD",
	[3] = ":GP1",
	[4] = ":GP2",
	[5] = ":KPDPWR_AND_RESIN",
	[6] = ":RESIN_N",
	[7] = ":KPDPWR_N",
};

#define QPNP_WARM_SEQ BIT(6)

static ssize_t pon_reason_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf) {
    char page[512] = {0};
    int len = 0;
	struct PMICHistoryKernelStruct *pmic_history_ptr = NULL;
	struct PMICRecordKernelStruct pmic_first_record;
	u8 pmic_device_index=0;
	u8 pon_index=0,pon_warm_reset_index=0;
	u8 pon_pon_reason1_reg_vaule=0,pon_warm_reset_reason1=0;
	u64 pmic_history_count=0;

	pmic_history_ptr = (struct PMICHistoryKernelStruct *)get_pmic_history();

	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 512-len, "PMIC|0|0x000000000000\n");
		memcpy(buf, page, len);
		return len;
	}

	pmic_first_record = pmic_history_ptr->pmic_record[0];
	pmic_history_count = pmic_history_ptr->log_count;

	for (pmic_device_index = 0;pmic_device_index<8;pmic_device_index++) {
		if (DATA_VALID_FLAG != pmic_first_record.pmic_pon_poff_reason[pmic_device_index].data_is_valid) {
			continue;
		}

		pon_pon_reason1_reg_vaule = pmic_first_record.pmic_pon_poff_reason[pmic_device_index].PON_PON_REASON1;
		pon_index = ffs(pon_pon_reason1_reg_vaule);
		if (0 == pon_index) {
			len += snprintf(&page[len],512-len, "PMIC|%d|0x%02X|NKNOW PON REASON\n",pmic_device_index,0x0);
			continue;
		}

		if (QPNP_WARM_SEQ & pmic_first_record.pmic_pon_poff_reason[pmic_device_index].PON_ON_REASON) {
			pon_warm_reset_reason1 = pmic_first_record.pmic_pon_poff_reason[pmic_device_index].PON_WARM_RESET_REASON1;
			pon_warm_reset_index = ffs(pon_pon_reason1_reg_vaule);
			len += snprintf(&page[len], 512-len, "PMIC|%d|0x%02X|WARM_SEQ:%s %s (1/%llu)\n",
													pmic_device_index,
													pon_pon_reason1_reg_vaule,
													pon_pon_reason1_str[pon_index-1],
													0==pon_warm_reset_index?"NULL":pon_warm_reset_reason1_str[pon_warm_reset_index-1],
													pmic_history_count);
		} else {
			len += snprintf(&page[len], 512-len, "PMIC|%d|0x%02X|PON_SEQ:%s (1/%llu)\n",
													pmic_device_index,
													pon_pon_reason1_reg_vaule,
													pon_pon_reason1_str[pon_index-1],
													pmic_history_count);
		}
	}

	memcpy(buf,page,len);
	return len;
}
pmic_info_attr_ro(pon_reason);
/**********************************************/

/**********************************************/
static ssize_t ocp_status_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
    char page[256] = {0};
    int len = 0;
	struct PMICHistoryKernelStruct *pmic_history_ptr = NULL;
	struct PMICRecordKernelStruct pmic_first_record;
	u8 pmic_device_index=0;

	pmic_history_ptr = (struct PMICHistoryKernelStruct *)get_pmic_history();

	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 256-len, "PMIC|0|0x000000000000\n");
		memcpy(buf,page,len);
		return len;
	}

	pmic_first_record = pmic_history_ptr->pmic_record[0];
	for (pmic_device_index = 0;pmic_device_index<8;pmic_device_index++) {
		if (DATA_VALID_FLAG != pmic_first_record.pmic_pon_poff_reason[pmic_device_index].data_is_valid) {
			continue;
		}
		len += snprintf(&page[len], 256-len, "PMIC|%u|0x%08X%02X%02X\n",
				pmic_device_index,
				pmic_first_record.pmic_pon_poff_reason[pmic_device_index].ldo_ocp_status,
				pmic_first_record.pmic_pon_poff_reason[pmic_device_index].spms_ocp_status,
				pmic_first_record.pmic_pon_poff_reason[pmic_device_index].bob_ocp_status);
	}

    memcpy(buf,page,len);
	return len;
}
pmic_info_attr_ro(ocp_status);

static struct attribute * gen2[] = {
    &pmic_history_magic_attr.attr,
	&pmic_history_count_attr.attr,
	&poff_reason_attr.attr,
	&pon_reason_attr.attr,
	&ocp_status_attr.attr,
	NULL,
};

static struct attribute_group attr_group = {
	.attrs = gen2,
};

/**********************************************/
/**************** PMIC GEN2 End ****************/

/**************** PMIC GEN3 Begin ****************/

enum pmic_pon_state {
	PMIC_PON_STATE_FAULT0		= 0x0,
	PMIC_PON_STATE_PON		= 0x1,
	PMIC_PON_STATE_POFF		= 0x2,
	PMIC_PON_STATE_ON		= 0x3,
	PMIC_PON_STATE_RESET		= 0x4,
	PMIC_PON_STATE_OFF		= 0x5,
	PMIC_PON_STATE_FAULT6		= 0x6,
	PMIC_PON_STATE_WARM_RESET	= 0x7,
	PMIC_PON_STATE_MAX			= 0x08,
};

static const char * const pmic_pon_state_label[] = {
	[PMIC_PON_STATE_FAULT0]		= "FAULT",
	[PMIC_PON_STATE_PON]		= "PON",
	[PMIC_PON_STATE_POFF]		= "POFF",
	[PMIC_PON_STATE_ON]		= "ON",
	[PMIC_PON_STATE_RESET]		= "RESET",
	[PMIC_PON_STATE_OFF]		= "OFF",
	[PMIC_PON_STATE_FAULT6]		= "FAULT",
	[PMIC_PON_STATE_WARM_RESET]	= "WARM_RESET",
};

enum pmic_pon_event {
	PMIC_PON_EVENT_PON_TRIGGER_RECEIVED	= 0x01,
	PMIC_PON_EVENT_OTP_COPY_COMPLETE	= 0x02,
	PMIC_PON_EVENT_TRIM_COMPLETE		= 0x03,
	PMIC_PON_EVENT_XVLO_CHECK_COMPLETE	= 0x04,
	PMIC_PON_EVENT_PMIC_CHECK_COMPLETE	= 0x05,
	PMIC_PON_EVENT_RESET_TRIGGER_RECEIVED	= 0x06,
	PMIC_PON_EVENT_RESET_TYPE		= 0x07,
	PMIC_PON_EVENT_WARM_RESET_COUNT		= 0x08,
	PMIC_PON_EVENT_FAULT_REASON_1_2		= 0x09,
	PMIC_PON_EVENT_FAULT_REASON_3		= 0x0A,
	PMIC_PON_EVENT_PBS_PC_DURING_FAULT	= 0x0B,
	PMIC_PON_EVENT_FUNDAMENTAL_RESET	= 0x0C,
	PMIC_PON_EVENT_PON_SEQ_START		= 0x0D,
	PMIC_PON_EVENT_PON_SUCCESS		= 0x0E,
	PMIC_PON_EVENT_WAITING_ON_PSHOLD	= 0x0F,
	PMIC_PON_EVENT_PMIC_SID1_FAULT		= 0x10,
	PMIC_PON_EVENT_PMIC_SID2_FAULT		= 0x11,
	PMIC_PON_EVENT_PMIC_SID3_FAULT		= 0x12,
	PMIC_PON_EVENT_PMIC_SID4_FAULT		= 0x13,
	PMIC_PON_EVENT_PMIC_SID5_FAULT		= 0x14,
	PMIC_PON_EVENT_PMIC_SID6_FAULT		= 0x15,
	PMIC_PON_EVENT_PMIC_SID7_FAULT		= 0x16,
	PMIC_PON_EVENT_PMIC_SID8_FAULT		= 0x17,
	PMIC_PON_EVENT_PMIC_SID9_FAULT		= 0x18,
	PMIC_PON_EVENT_PMIC_SID10_FAULT		= 0x19,
	PMIC_PON_EVENT_PMIC_SID11_FAULT		= 0x1A,
	PMIC_PON_EVENT_PMIC_SID12_FAULT		= 0x1B,
	PMIC_PON_EVENT_PMIC_SID13_FAULT		= 0x1C,
	PMIC_PON_EVENT_PMIC_VREG_READY_CHECK	= 0x20,
	PMIC_PON_EVENT_PMIC_MAX			= 0x21,
};

enum pmic_pon_reset_type {
	PMIC_PON_RESET_TYPE_WARM_RESET		= 0x1,
	PMIC_PON_RESET_TYPE_SHUTDOWN		= 0x4,
	PMIC_PON_RESET_TYPE_HARD_RESET		= 0x7,
};

static const char * const pmic_pon_reset_type_label[] = {
	[PMIC_PON_RESET_TYPE_WARM_RESET]	= "WARM_RESET",
	[PMIC_PON_RESET_TYPE_SHUTDOWN]		= "SHUTDOWN",
	[PMIC_PON_RESET_TYPE_HARD_RESET]	= "HARD_RESET",
};

static const char * const pmic_pon_fault_reason1[8] = {
	[0] = "GP_FAULT0",
	[1] = "GP_FAULT1",
	[2] = "GP_FAULT2",
	[3] = "GP_FAULT3",
	[4] = "MBG_FAULT",
	[5] = "OVLO",
	[6] = "UVLO",
	[7] = "AVDD_RB",
};

static const char * const pmic_pon_fault_reason2[8] = {
	[0] = "UNKNOWN(0)",
	[1] = "UNKNOWN(1)",
	[2] = "PMIC_RB",
	[3] = "FAULT_N",
	[4] = "FAULT_WATCHDOG",
	[5] = "PBS_NACK",
	[6] = "RESTART_PON",
	[7] = "OVERTEMP_STAGE3",
};

static const char * const pmic_pon_fault_reason3[8] = {
	[0] = "GP_FAULT4",
	[1] = "GP_FAULT5",
	[2] = "GP_FAULT6",
	[3] = "GP_FAULT7",
	[4] = "GP_FAULT8",
	[5] = "GP_FAULT9",
	[6] = "GP_FAULT10",
	[7] = "GP_FAULT11",
};

static const char * const pmic_pon_s3_reset_reason[8] = {
	[0] = "UNKNOWN(0)",
	[1] = "UNKNOWN(1)",
	[2] = "UNKNOWN(2)",
	[3] = "UNKNOWN(3)",
	[4] = "FAULT_N",
	[5] = "FAULT_WATCHDOG",
	[6] = "PBS_NACK",
	[7] = "KPDPWR_AND/OR_RESIN",
};

static const char * const pmic_pon_pon_pbl_status[8] = {
	[0] = "UNKNOWN(0)",
	[1] = "UNKNOWN(1)",
	[2] = "UNKNOWN(2)",
	[3] = "UNKNOWN(3)",
	[4] = "UNKNOWN(4)",
	[5] = "UNKNOWN(5)",
	[6] = "XVDD",
	[7] = "DVDD",
};

struct pmic_pon_trigger_mapping {
	u16		code;
	const char	*label;
};

static const struct pmic_pon_trigger_mapping pmic_pon_pon_trigger_map[] = {
	{0x0084, "PS_HOLD"},
	{0x0085, "HARD_RESET"},
	{0x0086, "RESIN_N"},
	{0x0087, "KPDPWR_N"},
	/* PM5100 USB PON trigger */
	{0x0202, "USB_CHARGER"},
	{0x0621, "RTC_ALARM"},
	{0x0640, "SMPL"},
	/* PMX75 USB PON trigger */
	{0x18A0, "USB_CHARGER"},
	{0x18C0, "PMIC_SID1_GPIO5"},
	/* PMI632 USB PON trigger */
	{0x2763, "USB_CHARGER"},
	/* PM8350B USB PON trigger */
	{0x31C2, "USB_CHARGER"},
	/* PM8550B USB PON trigger */
	/* PM7550BA USB PON trigger */
	{0x71C2, "USB_CHARGER"},
	/* PM7250B USB PON trigger */
	{0x8732, "USB_CHARGER"},
};

static const struct pmic_pon_trigger_mapping pmic_pon_reset_trigger_map[] = {
	{0x0080, "KPDPWR_N_S2"},
	{0x0081, "RESIN_N_S2"},
	{0x0082, "KPDPWR_N_AND_RESIN_N_S2"},
	{0x0083, "PMIC_WATCHDOG_S2"},
	{0x0084, "PS_HOLD"},
	{0x0085, "SW_RESET"},
	{0x0086, "RESIN_N_DEBOUNCE"},
	{0x0087, "KPDPWR_N_DEBOUNCE"},
	{0x21E3, "PMIC_SID2_BCL_ALARM"},
	{0x31F5, "PMIC_SID3_BCL_ALARM"},
	{0x11D0, "PMIC_SID1_OCP"},
	{0x21D0, "PMIC_SID2_OCP"},
	{0x41D0, "PMIC_SID4_OCP"},
	{0x51D0, "PMIC_SID5_OCP"},
};

static const enum pmic_pon_event pmic_pon_important_events[] = {
	PMIC_PON_EVENT_PON_TRIGGER_RECEIVED,
	PMIC_PON_EVENT_RESET_TRIGGER_RECEIVED,
	PMIC_PON_EVENT_RESET_TYPE,
	PMIC_PON_EVENT_FAULT_REASON_1_2,
	PMIC_PON_EVENT_FAULT_REASON_3,
	PMIC_PON_EVENT_FUNDAMENTAL_RESET,
	PMIC_PON_EVENT_PMIC_SID1_FAULT,
	PMIC_PON_EVENT_PMIC_SID2_FAULT,
	PMIC_PON_EVENT_PMIC_SID3_FAULT,
	PMIC_PON_EVENT_PMIC_SID4_FAULT,
	PMIC_PON_EVENT_PMIC_SID5_FAULT,
	PMIC_PON_EVENT_PMIC_SID6_FAULT,
	PMIC_PON_EVENT_PMIC_SID7_FAULT,
	PMIC_PON_EVENT_PMIC_SID8_FAULT,
	PMIC_PON_EVENT_PMIC_SID9_FAULT,
	PMIC_PON_EVENT_PMIC_SID10_FAULT,
	PMIC_PON_EVENT_PMIC_SID11_FAULT,
	PMIC_PON_EVENT_PMIC_SID12_FAULT,
	PMIC_PON_EVENT_PMIC_SID13_FAULT,
	PMIC_PON_EVENT_PMIC_VREG_READY_CHECK,
};

static bool pmic_pon_entry_is_important(const struct PmicGen3PonStateStruct *pon_state_machine)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(pmic_pon_important_events); i++)
		if (pon_state_machine->event == pmic_pon_important_events[i])
			return true;

	return false;
}

static int pmic_pon_log_print_reason(char *buf, int buf_size, u8 data,
					const char *const *reason)
{
	int pos = 0;
	int i;
	bool first;

	if (data == 0) {
		pos += scnprintf(buf + pos, buf_size - pos, "None");
	} else {
		first = true;
		for (i = 0; i < 8; i++) {
			if (data & BIT(i)) {
				pos += scnprintf(buf + pos, buf_size - pos,
						"%s%s",
						(first ? "" : ", "), reason[i]);
				first = false;
			}
		}
	}

	return pos;
}

static void pmic_pon_log_reset_entry(struct PmicGen3PonStateStruct *pon_log)
{
	pon_log->state = 0;
	pon_log->event = 0;
	pon_log->data1 = 0;
	pon_log->data0 = 0;
}

static bool pmic_pon_log_match_state_event(u8 expected_state, u8 expected_event,
					   u8 state, u8 event)
{
	return ((expected_state == state) && (expected_event == event)) ||
	       ((expected_state == PMIC_PON_STATE_MAX) && (expected_event == event)) ||
	       ((expected_state == state) && (expected_event == PMIC_PON_EVENT_PMIC_MAX));
}

static bool pmic_pon_log_should_skip_usb(u8 data0, u8 data1)
{
	return data0 == 0xC2 && data1 == 0x71;
}

static int get_pon_log_by_state_event(u8 state , u8 event ,
int skip , struct PMICGen3RecordKernelStruct *pmic_record_ptr , struct PmicGen3PonStateStruct *pon_log) {
	int i;
	struct PmicGen3PonStateStruct cur_log;

	if ((NULL == pmic_record_ptr) || (NULL == pon_log)) {
		return -1;
	}

	for (i = 0 ; i < MAX_STATE_RECORDS ; i++) {
		cur_log = pmic_record_ptr->pmic_state_machine_log[i];
		if (cur_log.state == 0 && cur_log.event == 0) {
			pmic_pon_log_reset_entry(pon_log);
			return -1;
		}

		if (!pmic_pon_log_match_state_event(state, event,
						    cur_log.state, cur_log.event))
			continue;

		if (skip > 0) {
			skip--;
		} else if (pmic_pon_log_should_skip_usb(cur_log.data0,
							cur_log.data1)) {
			*pon_log = cur_log;
			continue;
		} else {
			*pon_log = cur_log;
		}
		return i;
	}

	return -1;
}

#define BUF_SIZE 128

static int pmic_pon_parse_code_trigger(char *buf, int buf_size, int pos,
				       u16 data,
				       struct PmicGen3PonStateStruct *pon,
				       const struct pmic_pon_trigger_mapping *map,
				       int map_size, const char *prefix)
{
	const char *label = NULL;
	int i;

	for (i = 0; i < map_size; i++) {
		if (map[i].code == data) {
			label = map[i].label;
			break;
		}
	}

	pos += scnprintf(buf + pos, buf_size - pos, "%s", prefix);
	if (label) {
		pos += scnprintf(buf + pos, buf_size - pos, "%s", label);
	} else {
		pos += scnprintf(buf + pos, buf_size - pos,
				 "SID=0x%X, PID=0x%02X, IRQ=0x%X",
				 pon->data1 >> 4, (data >> 4) & 0xFF,
				 pon->data0 & 0x7);
	}

	return pos;
}

static int pmic_pon_append_fault_reason12(char *buf, int buf_size, int pos,
					  u8 data0, u8 data1, bool is_important,
					  const char *const *reason1_table,
					  const char *const *reason2_table)
{
	if (data0 || !is_important) {
		pos += scnprintf(buf + pos, buf_size - pos, "FAULT_REASON1=");
		pos += pmic_pon_log_print_reason(buf + pos, buf_size - pos,
						 data0, reason1_table);
	}
	if (data1 || !is_important) {
		pos += scnprintf(buf + pos, buf_size - pos, "%sFAULT_REASON2=",
				 (data0 || !is_important) ? "; " : "");
		pos += pmic_pon_log_print_reason(buf + pos, buf_size - pos,
						 data1, reason2_table);
	}

	return pos;
}

static int pmic_pon_parse_fundamental_reset(char *buf, int buf_size, int pos,
					    struct PmicGen3PonStateStruct *pon,
					    bool is_important)
{
	if (!pon->data0 && !pon->data1)
		is_important = false;

	pos += scnprintf(buf + pos, buf_size - pos, "Fundamental Reset: ");
	if (pon->data1 || !is_important) {
		pos += scnprintf(buf + pos, buf_size - pos, "PON_PBL_STATUS=");
		pos += pmic_pon_log_print_reason(buf + pos, buf_size - pos,
						 pon->data1, pmic_pon_pon_pbl_status);
	}
	if (pon->data0 || !is_important) {
		pos += scnprintf(buf + pos, buf_size - pos, "%sS3_RESET_REASON=",
				 (pon->data1 || !is_important) ? "; " : "");
		pos += pmic_pon_log_print_reason(buf + pos, buf_size - pos,
						 pon->data0, pmic_pon_s3_reset_reason);
	}

	return pos;
}

static int pmic_pon_parse_sid_fault(char *buf, int buf_size, int pos,
				    struct PmicGen3PonStateStruct *pon,
				    bool is_important)
{
	if (!pon->data0 && !pon->data1)
		is_important = false;

	pos += scnprintf(buf + pos, buf_size - pos, "PMIC SID%u ",
			 pon->event - PMIC_PON_EVENT_PMIC_SID1_FAULT + 1);

	return pmic_pon_append_fault_reason12(buf, buf_size, pos,
					      pon->data0, pon->data1, is_important,
					      pmic_pon_fault_reason1,
					      pmic_pon_fault_reason2);
}

static bool pmic_pon_log_format_basic_boot(struct PmicGen3PonStateStruct *pon,
					   char *buf, u16 data)
{
	switch (pon->event) {
	case PMIC_PON_EVENT_OTP_COPY_COMPLETE:
		scnprintf(buf, BUF_SIZE,
			  "OTP Copy Complete: last addr written=0x%04X", data);
		return true;

	case PMIC_PON_EVENT_TRIM_COMPLETE:
		scnprintf(buf, BUF_SIZE, "Trim Complete: %u bytes written", data);
		return true;

	case PMIC_PON_EVENT_XVLO_CHECK_COMPLETE:
		scnprintf(buf, BUF_SIZE, "XVLO Check Complete");
		return true;

	case PMIC_PON_EVENT_PMIC_CHECK_COMPLETE:
		scnprintf(buf, BUF_SIZE, "PMICs Detected: SID Mask=0x%04X", data);
		return true;

	case PMIC_PON_EVENT_WARM_RESET_COUNT:
		scnprintf(buf, BUF_SIZE, "Warm Reset Count: %u", data);
		return true;

	default:
		return false;
	}
}

static bool pmic_pon_log_format_basic_state(struct PmicGen3PonStateStruct *pon,
					    char *buf, u16 data)
{
	switch (pon->event) {
	case PMIC_PON_EVENT_PBS_PC_DURING_FAULT:
		scnprintf(buf, BUF_SIZE, "PBS PC at Fault: 0x%04X", data);
		return true;

	case PMIC_PON_EVENT_PON_SEQ_START:
		scnprintf(buf, BUF_SIZE, "Begin PON Sequence");
		return true;

	case PMIC_PON_EVENT_PON_SUCCESS:
		scnprintf(buf, BUF_SIZE, "PON Successful");
		return true;

	case PMIC_PON_EVENT_WAITING_ON_PSHOLD:
		scnprintf(buf, BUF_SIZE, "Waiting on PS_HOLD");
		return true;

	default:
		return false;
	}
}

static bool pmic_pon_log_format_basic(struct PmicGen3PonStateStruct *pon,
				      char *buf, u16 data)
{
	if (pmic_pon_log_format_basic_boot(pon, buf, data))
		return true;

	return pmic_pon_log_format_basic_state(pon, buf, data);
}

static bool pmic_pon_log_format_triggers(struct PmicGen3PonStateStruct *pon,
					 char *buf, u16 data)
{
	switch (pon->event) {
	case PMIC_PON_EVENT_PON_TRIGGER_RECEIVED:
		pmic_pon_parse_code_trigger(buf, BUF_SIZE, 0, data, pon,
					    pmic_pon_pon_trigger_map,
					    ARRAY_SIZE(pmic_pon_pon_trigger_map),
					    "PON Trigger: ");
		return true;

	case PMIC_PON_EVENT_RESET_TRIGGER_RECEIVED:
		pmic_pon_parse_code_trigger(buf, BUF_SIZE, 0, data, pon,
					    pmic_pon_reset_trigger_map,
					    ARRAY_SIZE(pmic_pon_reset_trigger_map),
					    "Reset Trigger: ");
		return true;

	default:
		return false;
	}
}

static bool pmic_pon_log_format_fault_misc(struct PmicGen3PonStateStruct *pon,
					   char *buf, u16 data)
{
	switch (pon->event) {
	case PMIC_PON_EVENT_RESET_TYPE:
		if (pon->data0 < ARRAY_SIZE(pmic_pon_reset_type_label) &&
		    pmic_pon_reset_type_label[pon->data0])
			scnprintf(buf, BUF_SIZE, "Reset Type: %s",
				  pmic_pon_reset_type_label[pon->data0]);
		else
			scnprintf(buf, BUF_SIZE, "Reset Type: UNKNOWN (%u)",
				  pon->data0);
		return true;

	case PMIC_PON_EVENT_PMIC_VREG_READY_CHECK:
		scnprintf(buf, BUF_SIZE, "VREG Check: %sVREG_FAULT detected",
			  data ? "" : "No ");
		return true;

	default:
		return false;
	}
}

static bool pmic_pon_log_format_fault_reasons(struct PmicGen3PonStateStruct *pon,
					      char *buf, bool is_important)
{
	int pos = 0;

	switch (pon->event) {
	case PMIC_PON_EVENT_FAULT_REASON_1_2:
		if (!pon->data0 && !pon->data1)
			is_important = false;
		pmic_pon_append_fault_reason12(buf, BUF_SIZE, pos,
					       pon->data0, pon->data1,
					       is_important,
					       pmic_pon_fault_reason1,
					       pmic_pon_fault_reason2);
		return true;

	case PMIC_PON_EVENT_FAULT_REASON_3:
		if (!pon->data0)
			is_important = false;
		pos += scnprintf(buf + pos, BUF_SIZE - pos, "FAULT_REASON3=");
		pmic_pon_log_print_reason(buf + pos, BUF_SIZE - pos,
					  pon->data0, pmic_pon_fault_reason3);
		return true;

	case PMIC_PON_EVENT_FUNDAMENTAL_RESET:
		pmic_pon_parse_fundamental_reset(buf, BUF_SIZE, pos,
						 pon, is_important);
		return true;

	case PMIC_PON_EVENT_PMIC_SID1_FAULT ... PMIC_PON_EVENT_PMIC_SID13_FAULT:
		pmic_pon_parse_sid_fault(buf, BUF_SIZE, pos, pon, is_important);
		return true;

	default:
		return false;
	}
}

static bool pmic_pon_log_format_faults(struct PmicGen3PonStateStruct *pon,
				       char *buf, bool is_important, u16 data)
{
	if (pmic_pon_log_format_fault_misc(pon, buf, data))
		return true;

	return pmic_pon_log_format_fault_reasons(pon, buf, is_important);
}

static void pmic_pon_log_format_buf(struct PmicGen3PonStateStruct *pon,
				    char *buf, bool is_important)
{
	u16 data;

	data = (pon->data1 << 8) | pon->data0;
	buf[0] = 0;

	if (pmic_pon_log_format_basic(pon, buf, data))
		return;
	if (pmic_pon_log_format_triggers(pon, buf, data))
		return;
	if (pmic_pon_log_format_faults(pon, buf, is_important, data))
		return;

	scnprintf(buf, BUF_SIZE, "Unknown Event (0x%02X): data=0x%04X",
		  pon->event, data);
}

static int pmic_pon_log_parse(struct PmicGen3PonStateStruct *pon_state_machine,
			      char *parse_log)
{
	char buf[BUF_SIZE];
	bool is_important;

	if (!pon_state_machine || !parse_log)
		return -1;

	is_important = pmic_pon_entry_is_important(pon_state_machine);
	pmic_pon_log_format_buf(pon_state_machine, buf, is_important);
	scnprintf(parse_log, BUF_SIZE, "%s", buf);

	return 0;
}

/**********************************************/
#define XVDD_UVLO_STATE_SHOW_SIZE 8

#define PMIC_GEN3_INFO_MAGIC_STR "GEN3PMIC"

static bool pmic_gen3_history_valid(struct PMICGen3HistoryKernelStruct *ptr)
{
	if (!ptr)
		return false;

	if (!memcmp(ptr->pmic_magic, PMIC_GEN3_INFO_MAGIC_STR,
		    sizeof(ptr->pmic_magic)))
		return true;
	if (!memcmp(ptr->pmic_magic, PMIC_GEN3_NVMEM_MAGIC_STR,
		    sizeof(ptr->pmic_magic)))
		return true;

	return false;
}

static ssize_t pmic_history_magic_gen3_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
	char page[16] = {0};
	int len = 0;
	struct PMICGen3HistoryKernelStruct *pmic_history_ptr = NULL;

	pmic_history_ptr = (struct PMICGen3HistoryKernelStruct *)get_pmic_history();
	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 16-len, "NULL\n");
	} else {
		len += snprintf(&page[len], 16-len, "%s\n", pmic_history_ptr->pmic_magic);
	}
	memcpy(buf, page, len);
	return len;
}
pmic_gen3_info_attr_ro(pmic_history_magic);

/**********************************************/
/**********************************************/
/* XVDD state: 1 = XVDD occurred (FUNDAMENTAL_RESET with data1 bit6), 0 = not */
static ssize_t xvdd_state_gen3_show(struct kobject *kobj,
	struct kobj_attribute *attr, char *buf)
{
	int i;
	struct PMICGen3HistoryKernelStruct *pmic_history_ptr = NULL;
	const struct PMICGen3RecordKernelStruct *first_record;
	u64 pmic_history_count;

	pmic_history_ptr = (struct PMICGen3HistoryKernelStruct *)get_pmic_history();
	if (!pmic_gen3_history_valid(pmic_history_ptr))
		return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "0\n");

	pmic_history_count = pmic_history_ptr->log_count;
	if (pmic_history_count == 0 || pmic_history_count > MAX_HISTORY_COUNT)
		return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "0\n");

	first_record = &pmic_history_ptr->pmic_record[0];
	for (i = 0; i < MAX_STATE_RECORDS; i++) {
		const struct PmicGen3PonStateStruct *log =
			&first_record->pmic_state_machine_log[i];

		/* FUNDAMENTAL_RESET event with data1 bit6 = XVDD */
		if (log->event == PMIC_PON_EVENT_FUNDAMENTAL_RESET &&
		    (log->data1 & BIT(6)))
			return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "1\n");
	}

	return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "0\n");
}
pmic_gen3_info_attr_ro(xvdd_state);
/**********************************************/
static ssize_t pmic_history_count_gen3_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
	char page[16] = {0};
	int len = 0;
	struct PMICGen3HistoryKernelStruct *pmic_history_ptr = NULL;

	pmic_history_ptr = (struct PMICGen3HistoryKernelStruct *)get_pmic_history();
	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 16-len, "NULL\n");
	} else {
		len += snprintf(&page[len], 16-len, "%llu\n", pmic_history_ptr->log_count);
	}
	memcpy(buf, page, len);
	return len;
}
pmic_gen3_info_attr_ro(pmic_history_count);

#define POFF_STR_SIZE 1024
/**********************************************/
static int poff_reason_page_append(char *page, int len, int page_size,
				   const char *fmt, ...)
{
	va_list args;
	int avail;
	int ret;

	if (len >= page_size - 1)
		return len;

	avail = page_size - len;
	va_start(args, fmt);
	ret = vscnprintf(page + len, avail, fmt, args);
	va_end(args);

	if (ret <= 0)
		return len;

	if (ret >= avail)
		len += avail - 1;
	else
		len += ret;

	return len;
}

static void pmic_collect_sdi_fault_logs(struct PMICGen3RecordKernelStruct *record,
					char *out, size_t out_size)
{
	int i, tmp_len = 0, ret_len;
	char temp_log_str[128];
	struct PmicGen3PonStateStruct tmp_pon_log;

	if (!record || !out || out_size == 0)
		return;

	out[0] = 0;
	for (i = PMIC_PON_EVENT_PMIC_SID1_FAULT;
	     i < PMIC_PON_EVENT_PMIC_VREG_READY_CHECK; i++) {
		if (get_pon_log_by_state_event(PMIC_PON_STATE_FAULT6, i, 0,
					       record, &tmp_pon_log) == -1)
			continue;
		if (tmp_len >= out_size - 1)
			break;

		memset(temp_log_str, 0, sizeof(temp_log_str));
		pmic_pon_log_parse(&tmp_pon_log, temp_log_str);
		ret_len = snprintf(out + tmp_len, out_size - tmp_len,
				   "%s:", temp_log_str);
		if (ret_len > 0 && ret_len < (out_size - tmp_len))
			tmp_len += ret_len;
		else
			break;
	}
}

static bool poff_reason_try_fundamental(char *page, int *len, int show_count,
					struct PMICGen3RecordKernelStruct *record,
					u64 pmic_history_count)
{
	struct PmicGen3PonStateStruct tmp_pon_log;
	char parse_log_str1[128] = {0};
	u8 l1_poff_code;
	u16 l2_poff_code;

	if (get_pon_log_by_state_event(PMIC_PON_STATE_MAX,
				       PMIC_PON_EVENT_FUNDAMENTAL_RESET, 0,
				       record, &tmp_pon_log) == -1)
		return false;

	l1_poff_code = 0x08;
	l2_poff_code = tmp_pon_log.data1 << 8 | tmp_pon_log.data0;
	pmic_pon_log_parse(&tmp_pon_log, parse_log_str1);
	*len = poff_reason_page_append(page, *len, POFF_STR_SIZE,
				       "PMIC|%d|0x%02X|0x%04X|%s (%llu)\n",
				       show_count, l1_poff_code, l2_poff_code,
				       parse_log_str1, pmic_history_count);
	return true;
}

static bool poff_reason_try_fault6(char *page, int *len, int show_count,
				   struct PMICGen3RecordKernelStruct *record,
				   u64 pmic_history_count)
{
	struct PmicGen3PonStateStruct tmp_pon_log;
	char parse_log_str1[128] = {0};
	char parse_log_str2[128] = {0};
	char parse_log_str4[256] = {0};
	u8 l1_poff_code;
	u16 l2_poff_code;

	if (get_pon_log_by_state_event(PMIC_PON_STATE_FAULT6,
				       PMIC_PON_EVENT_FAULT_REASON_1_2, 0,
				       record, &tmp_pon_log) == -1)
		return false;

	l1_poff_code = 0x40;
	l2_poff_code = tmp_pon_log.data1 << 8 | tmp_pon_log.data0;
	pmic_pon_log_parse(&tmp_pon_log, parse_log_str1);
	if (get_pon_log_by_state_event(PMIC_PON_STATE_FAULT6,
				       PMIC_PON_EVENT_FAULT_REASON_3, 0,
				       record, &tmp_pon_log) != -1) {
		pmic_pon_log_parse(&tmp_pon_log, parse_log_str2);
	} else {
		snprintf(parse_log_str2, 32, "Can't find Fault_REASON3");
	}
	pmic_collect_sdi_fault_logs(record, parse_log_str4,
				    sizeof(parse_log_str4));
	*len = poff_reason_page_append(page, *len, POFF_STR_SIZE,
				       "PMIC|%d|0x%02X|0x%04X|%s,%s,%s (%llu)\n",
				       show_count, l1_poff_code, l2_poff_code,
				       parse_log_str1, parse_log_str2,
				       parse_log_str4, pmic_history_count);
	return true;
}

static bool poff_reason_try_reset(char *page, int *len, int show_count,
				  struct PMICGen3RecordKernelStruct *record,
				  u64 pmic_history_count)
{
	struct PmicGen3PonStateStruct tmp_pon_log;
	char parse_log_str1[128] = {0};
	char parse_log_str2[128] = {0};
	char parse_log_str3[128] = {0};
	u8 l1_poff_code;
	u16 l2_poff_code;
	int skip = 0;

	if (get_pon_log_by_state_event(PMIC_PON_STATE_RESET,
				       PMIC_PON_EVENT_RESET_TYPE, 0,
				       record, &tmp_pon_log) == -1)
		return false;

	l1_poff_code = 0x80;
	pmic_pon_log_parse(&tmp_pon_log, parse_log_str1);
	if (PMIC_PON_RESET_TYPE_WARM_RESET == tmp_pon_log.data0) {
		if (get_pon_log_by_state_event(PMIC_PON_STATE_WARM_RESET,
					       PMIC_PON_EVENT_WARM_RESET_COUNT,
					       0, record, &tmp_pon_log) != -1) {
			pmic_pon_log_parse(&tmp_pon_log, parse_log_str3);
			skip = tmp_pon_log.data1 << 8 | tmp_pon_log.data0;
			skip = skip > 0 ? skip - 1 : 0;
		} else {
			skip = 2;
		}
	}
	if (get_pon_log_by_state_event(PMIC_PON_STATE_RESET,
				       PMIC_PON_EVENT_RESET_TRIGGER_RECEIVED,
				       skip, record, &tmp_pon_log) != -1) {
		pmic_pon_log_parse(&tmp_pon_log, parse_log_str2);
		l2_poff_code = tmp_pon_log.data1 << 8 | tmp_pon_log.data0;
	} else {
		l2_poff_code = 0;
		snprintf(parse_log_str2, 32, "can't find RESET_TRIGGER");
	}
	*len = poff_reason_page_append(page, *len, POFF_STR_SIZE,
				       "PMIC|%d|0x%02X|0x%04X|%s,%s,%s (%llu)\n",
				       show_count, l1_poff_code, l2_poff_code,
				       parse_log_str1, parse_log_str2,
				       parse_log_str3, pmic_history_count);
	return true;
}

static ssize_t poff_reason_gen3_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf) {
	char *page = NULL;
	int len = 0, show_count = 0;
	struct PMICGen3HistoryKernelStruct *pmic_history_ptr = NULL;
	struct PMICGen3RecordKernelStruct pmic_first_record = {0};
	u64 pmic_history_count;

	page = (char *)kmalloc(POFF_STR_SIZE, GFP_KERNEL);
	if (!page) {
		return scnprintf(buf, 32, "PMIC|0|0x00|0x0000|NULL\n");
	}

	pmic_history_ptr = (struct PMICGen3HistoryKernelStruct *)get_pmic_history();

	if (NULL == pmic_history_ptr) {
		len = poff_reason_page_append(page, len, POFF_STR_SIZE,
					      "PMIC|0|0x00|0x0000|NULL\n");
		goto show_info_done;
	}

	pmic_history_count = pmic_history_ptr->log_count;
	if (pmic_history_count > 4) {
		len = poff_reason_page_append(page, len, POFF_STR_SIZE,
					      "PMIC|0|0x00|0x0000|NULL\n");
		goto show_info_done;
	}

	for (show_count = 0; show_count < pmic_history_count; show_count++) {
		pmic_first_record = pmic_history_ptr->pmic_record[show_count];
		if (poff_reason_try_fundamental(page, &len, show_count,
					       &pmic_first_record,
					       pmic_history_count))
			continue;
		if (poff_reason_try_fault6(page, &len, show_count,
					   &pmic_first_record, pmic_history_count))
			continue;
		if (poff_reason_try_reset(page, &len, show_count,
					  &pmic_first_record, pmic_history_count))
			continue;
		len = poff_reason_page_append(page, len, POFF_STR_SIZE,
					      "PMIC|%d|0x00|0x0000|Can't parse poff reason (%lld)\n",
					      show_count, pmic_history_count);
	}

show_info_done:
	if (len >= POFF_STR_SIZE)
		len = POFF_STR_SIZE - 1;
	memcpy(buf, page, len);
	if (page) {
		kfree(page);
		page = NULL;
	}
	return len;
}
pmic_gen3_info_attr_ro(poff_reason);
/**********************************************/

static ssize_t pon_reason_gen3_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf) {
	char page[512] = {0};
	int len = 0, show_count = 0;
	struct PMICGen3HistoryKernelStruct *pmic_history_ptr = NULL;
	struct PMICGen3RecordKernelStruct pmic_first_record;
	u64 pmic_history_count;
	struct PmicGen3PonStateStruct tmp_pon_log;
	char parse_log_str1[128] = {0};
	u16  pon_code = 0;

	pmic_history_ptr = (struct PMICGen3HistoryKernelStruct *)get_pmic_history();

	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 512-len, "PMIC|0|0x000000000000\n");
		memcpy(buf, page, len);
		return len;
	}

	pmic_history_count = pmic_history_ptr->log_count;
	if (pmic_history_count > 4) {
		len += snprintf(&page[len], 512-len, "PMIC|0|0x000000000000\n");
		memcpy(buf, page, len);
		return len;
	}

	for (show_count = 0 ;show_count < pmic_history_count; show_count++) {
	pmic_first_record = pmic_history_ptr->pmic_record[show_count];
	if(-1 != get_pon_log_by_state_event(PMIC_PON_STATE_OFF,
						PMIC_PON_EVENT_PON_TRIGGER_RECEIVED,
						0,
						&pmic_first_record,
						&tmp_pon_log)) {
			pon_code = tmp_pon_log.data1 << 8 | tmp_pon_log.data0;
			pmic_pon_log_parse(&tmp_pon_log, parse_log_str1);
			len += snprintf(&page[len], 512-len, "PMIC|%d|0x%04X|%s (%llu)\n",
							show_count,
							pon_code,
							parse_log_str1,
							pmic_history_count);
	} else {
			len += snprintf(&page[len], 512-len, "PMIC|%d|0x00|Can't parse pon reason (%llu)\n", show_count, pmic_history_count);
	}
	}

	memcpy(buf, page, len);
	return len;
}
pmic_gen3_info_attr_ro(pon_reason);

/**********************************************/
static ssize_t ocp_status_gen3_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
	char page[256] = {0};
	int len = 0;
	struct PMICGen3HistoryKernelStruct *pmic_history_ptr = NULL;
	struct PMICGen3RecordKernelStruct pmic_first_record;
	struct PMICOcplogRecoedStruct *ocp_info_ptr = NULL;
        u8 ocp_device_index = 0;
	u8 pmic_device_index = 0;

	if (oplus_ocp_device) {
		ocp_info_ptr = (struct PMICOcplogRecoedStruct *)get_ocp_state();
		if (NULL == ocp_info_ptr) {
			len += snprintf(&page[len], 256-len, "PMIC|0|0x000000000000\n");
			memcpy(buf, page, len);
			return len;
		}

		for (ocp_device_index = 0; ocp_device_index < 3; ocp_device_index++) {
		    len += snprintf(&page[len], 256-len, "PMIC|%u|ppid=0x%03X, mode=%u\n",
				    ocp_device_index,
				    ocp_info_ptr->ocp_record[ocp_device_index].ppid,
				    ocp_info_ptr->ocp_record[ocp_device_index].mode_at_ocp);
		}
	} else {
	pmic_history_ptr = (struct PMICGen3HistoryKernelStruct *)get_pmic_history();

	if (NULL == pmic_history_ptr) {
		len += snprintf(&page[len], 256-len, "PMIC|0|0x000000000000\n");
		memcpy(buf, page, len);
		return len;
	}

	pmic_first_record = pmic_history_ptr->pmic_record[0];
	for (pmic_device_index = 0; pmic_device_index < 8; pmic_device_index++) {
		if(DATA_VALID_FLAG != pmic_first_record.pmic_ocp_record[pmic_device_index].data_is_valid) {
			continue;
		}
		len += snprintf(&page[len], 256-len, "PMIC|%u|0x%08X%02X%02X\n",
				pmic_device_index,
				pmic_first_record.pmic_ocp_record[pmic_device_index].ldo_ocp_status,
				pmic_first_record.pmic_ocp_record[pmic_device_index].spms_ocp_status,
				pmic_first_record.pmic_ocp_record[pmic_device_index].bob_ocp_status);
	}
	}

	memcpy(buf, page, len);
	return len;
}
pmic_gen3_info_attr_ro(ocp_status);
/**********************************************/
/**********************************************/
static ssize_t uvlo_state_gen3_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
	int i;
	struct PMICGen3HistoryKernelStruct *pmic_history_ptr = NULL;
	const struct PMICGen3RecordKernelStruct *first_record;
	u64 pmic_history_count;

	pmic_history_ptr = (struct PMICGen3HistoryKernelStruct *)get_pmic_history();
	if (!pmic_gen3_history_valid(pmic_history_ptr))
		return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "0\n");

	pmic_history_count = pmic_history_ptr->log_count;
	if (pmic_history_count == 0 || pmic_history_count > MAX_HISTORY_COUNT)
		return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "0\n");

	first_record = &pmic_history_ptr->pmic_record[0];
	for (i = 0; i < MAX_STATE_RECORDS; i++) {
		const struct PmicGen3PonStateStruct *log =
			&first_record->pmic_state_machine_log[i];

		/* state 6 should care */
		if (log->state == PMIC_PON_STATE_FAULT6 &&
		    (log->data0 & BIT(6)))
			return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "1\n");
	}

	return scnprintf(buf, XVDD_UVLO_STATE_SHOW_SIZE, "0\n");
}
pmic_gen3_info_attr_ro(uvlo_state);
/**********************************************/

/**********************************************/

static struct attribute * gen3[] = {
	&pmic_history_magic_gen3_attr.attr,
	&pmic_history_count_gen3_attr.attr,
	&poff_reason_gen3_attr.attr,
	&pon_reason_gen3_attr.attr,
	&ocp_status_gen3_attr.attr,
	&uvlo_state_gen3_attr.attr,
	&xvdd_state_gen3_attr.attr,
	NULL,
};

static struct attribute_group attr_gen3_group = {
	.attrs = gen3,
};

/**************** PMIC GEN3 End ****************/

struct kobject *pmic_info_kobj;

static int __init pmic_info_init(void)
{
	int error;

	u64 *magic;

	/* add driver read pmic machine state log from nvmem,for xblloader code-close*/
	pmic_pon_log_driver_init();
	pmic_ocp_dev_driver_init();
	pmic_ocp_state_driver_init();

	pmic_info_kobj = kobject_create_and_add("pmic_info", NULL);
	if(!pmic_info_kobj)
		return -ENOMEM;
	magic = (u64 *)get_pmic_history();

	if(NULL == magic) {
		return 0;
	}

	if(PMIC_GEN3_INFO_MAGIC == *magic || PMIC_GEN3_NVMEM_MAGIC == *magic) {
		error = sysfs_create_group(pmic_info_kobj, &attr_gen3_group);
	} else {
		error = sysfs_create_group(pmic_info_kobj, &attr_group);
	}
	if (error)
		return error;
	return 0;
}

late_initcall_sync(pmic_info_init);

MODULE_LICENSE("GPL v2");

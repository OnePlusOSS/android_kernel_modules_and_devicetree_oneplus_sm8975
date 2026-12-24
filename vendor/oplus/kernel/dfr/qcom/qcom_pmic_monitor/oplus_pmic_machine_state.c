/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2018-2021 Oplus. All rights reserved.
 */
/*==============================================================================

FILE:      oplus_pmic_machine_state.c

DESCRIPTION:
sm8450 XBL-Loader drivers are being integrated into the XBL-SC image
OEMs will not be able to access and modify the source files that were loaded by.
We read pmic machine state from nvmem

=============================================================================*/

#include <linux/err.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/nvmem-consumer.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/string.h>
#include <linux/printk.h>
#include <linux/version.h>

#include "oplus_pmic_info.h"

struct PMICGen3HistoryKernelStruct PmicGen3RecordNVMEM;
static int nvmem_pmic_info_flag = 0;

/* SDAM NVMEM register offsets: */
#define REG_SDAM_COUNT		0x45
#define REG_PUSH_PTR		0x46
#define REG_PUSH_SDAM_NUM	0x47
#define REG_FIFO_DATA_START	0x4B
#define REG_FIFO_DATA_END	0xBF

/* PMIC PON LOG binary format in the FIFO: */
struct pmic_pon_log_entry {
	u8	state;
	u8	event;
	u8	data1;
	u8	data0;
};

#define FIFO_SIZE		(REG_FIFO_DATA_END - REG_FIFO_DATA_START + 1)
#define FIFO_ENTRY_SIZE		(sizeof(struct pmic_pon_log_entry))

#define IPC_LOG_PAGES	3

struct pmic_pon_log_dev {
	struct device			*dev;
	struct pmic_pon_log_entry	*log;
	int				log_len;
	int				log_max_entries;
	// void				*ipc_log;
	struct nvmem_device		**nvmem;
	int				nvmem_count;
	int				sdam_fifo_count;
};

enum pmic_pon_state {
	PMIC_PON_STATE_FAULT0		= 0x0,
	PMIC_PON_STATE_PON		= 0x1,
	PMIC_PON_STATE_POFF		= 0x2,
	PMIC_PON_STATE_ON		= 0x3,
	PMIC_PON_STATE_RESET		= 0x4,
	PMIC_PON_STATE_OFF		= 0x5,
	PMIC_PON_STATE_FAULT6		= 0x6,
	PMIC_PON_STATE_WARM_RESET	= 0x7,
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
};

int use_nvmem_pmic_info(void) {
	return !!nvmem_pmic_info_flag;
}

static int pmic_pon_log_read_entry(struct pmic_pon_log_dev *pon_dev,
		u32 entry_start_index, struct pmic_pon_log_entry *entry)
{
	u8 *buf = (u8 *)entry;
	int ret, len, fifo_total_size, entry_start_sdam, entry_start_addr, i;

	fifo_total_size = FIFO_SIZE * pon_dev->sdam_fifo_count;
	entry_start_index = entry_start_index % fifo_total_size;
	entry_start_sdam = entry_start_index / FIFO_SIZE;
	entry_start_addr = (entry_start_index % FIFO_SIZE)
				+ REG_FIFO_DATA_START;

	if (entry_start_addr + FIFO_ENTRY_SIZE - 1 > REG_FIFO_DATA_END) {
		/* The entry continues beyond the end of this SDAM */
		len = FIFO_SIZE - (entry_start_index % FIFO_SIZE);
		ret = nvmem_device_read(pon_dev->nvmem[entry_start_sdam],
					entry_start_addr, len, buf);
		if (ret < 0)
			return ret;
		i = (entry_start_sdam + 1) % pon_dev->sdam_fifo_count;
		ret = nvmem_device_read(pon_dev->nvmem[i], REG_FIFO_DATA_START,
					FIFO_ENTRY_SIZE - len, &buf[len]);
	} else {
		ret = nvmem_device_read(pon_dev->nvmem[entry_start_sdam],
					entry_start_addr, FIFO_ENTRY_SIZE, buf);
	}

	return ret;
}

void *get_pmic_history_from_nvmem(void) {
	return &PmicGen3RecordNVMEM;
}

static void pmic_gen3_set_nvmem_magic(void)
{
	PmicGen3RecordNVMEM.pmic_magic[0] = 'V';
	PmicGen3RecordNVMEM.pmic_magic[1] = 'M';
	PmicGen3RecordNVMEM.pmic_magic[2] = 'E';
	PmicGen3RecordNVMEM.pmic_magic[3] = 'M';
	PmicGen3RecordNVMEM.pmic_magic[4] = 'P';
	PmicGen3RecordNVMEM.pmic_magic[5] = 'M';
	PmicGen3RecordNVMEM.pmic_magic[6] = 'I';
	PmicGen3RecordNVMEM.pmic_magic[7] = 'C';
}

static void pmic_gen3_reset_record(struct PMICGen3RecordKernelStruct *record,
				   int *machine_state_ptr)
{
	*machine_state_ptr = 0;
	memset(record, 0, sizeof(*record));
}

static void pmic_gen3_append_state(struct PMICGen3RecordKernelStruct *record,
				   int *machine_state_ptr,
				   const struct pmic_pon_log_entry *state)
{
	if (*machine_state_ptr >= MAX_STATE_RECORDS)
		return;

	record->pmic_state_machine_log[*machine_state_ptr].state = state->state;
	record->pmic_state_machine_log[*machine_state_ptr].event = state->event;
	record->pmic_state_machine_log[*machine_state_ptr].data1 = state->data1;
	record->pmic_state_machine_log[*machine_state_ptr].data0 = state->data0;
	(*machine_state_ptr)++;
}

static bool pmic_gen3_should_push_on_pon_success(int warm_reset_count)
{
	return warm_reset_count == 0 || warm_reset_count == 1;
}

static bool pmic_gen3_push_record(const struct PMICGen3RecordKernelStruct *record,
				  int *pmic_record_count)
{
	if (*pmic_record_count >= MAX_HISTORY_COUNT)
		return false;

	PmicGen3RecordNVMEM.pmic_record[*pmic_record_count] = *record;
	pmic_gen3_set_nvmem_magic();
	PmicGen3RecordNVMEM.log_count++;
	(*pmic_record_count)++;

	return true;
}

static int sort_and_push_machine_state(struct pmic_pon_log_dev *pon_dev) {
	int pmic_record_count = 0, machine_state_ptr = 0;
	int i, warm_reset_count = 0;
	struct pmic_pon_log_entry cur_machine_state;
	struct PMICGen3RecordKernelStruct PmicGen3Record;

	memset(&PmicGen3Record, 0, sizeof(struct PMICGen3RecordKernelStruct));

	for (i = 1 ; i < pon_dev->log_len; i++) {
		cur_machine_state = pon_dev->log[(pon_dev->log_len-1)- i];
		pmic_gen3_append_state(&PmicGen3Record, &machine_state_ptr,
				       &cur_machine_state);

		switch(cur_machine_state.event) {
		case PMIC_PON_EVENT_PON_SUCCESS:
			if (pmic_gen3_should_push_on_pon_success(warm_reset_count) &&
			    pmic_gen3_push_record(&PmicGen3Record, &pmic_record_count))
				pmic_gen3_reset_record(&PmicGen3Record, &machine_state_ptr);
			break;

		case PMIC_PON_EVENT_FUNDAMENTAL_RESET:
			if (pmic_gen3_push_record(&PmicGen3Record, &pmic_record_count))
				pmic_gen3_reset_record(&PmicGen3Record, &machine_state_ptr);
			break;

		case PMIC_PON_EVENT_WARM_RESET_COUNT:
			warm_reset_count = 0;
			/* Byte0: warm reset count */
			if(cur_machine_state.data0 != 0) {
				warm_reset_count = cur_machine_state.data0;
			}
			break;

			default:
			break;
		}

		if (pmic_record_count >= MAX_HISTORY_COUNT)
			break;
	}

	return 0;
}

static int pmic_pon_log_get_fifo_end(struct pmic_pon_log_dev *pon_dev,
				     int *fifo_index_end)
{
	u8 addr_end;
	u8 sdam_end;
	u8 buf;
	int ret;

	ret = nvmem_device_read(pon_dev->nvmem[0], REG_PUSH_PTR, 1, &buf);
	if (ret < 0)
		return ret;
	addr_end = buf;

	if (addr_end < REG_FIFO_DATA_START || addr_end > REG_FIFO_DATA_END) {
		dev_err(pon_dev->dev, "unexpected PON log end address: %02X\n",
			addr_end);
		return -EINVAL;
	}

	ret = nvmem_device_read(pon_dev->nvmem[0], REG_PUSH_SDAM_NUM, 1, &buf);
	if (ret < 0)
		return ret;
	sdam_end = buf;

	if (sdam_end >= pon_dev->sdam_fifo_count) {
		dev_err(pon_dev->dev, "unexpected PON log end SDAM index: %d\n",
			sdam_end);
		return -EINVAL;
	}

	*fifo_index_end = sdam_end * FIFO_SIZE + addr_end - REG_FIFO_DATA_START;

	return 0;
}

static int pmic_pon_log_collect_entries(struct pmic_pon_log_dev *pon_dev,
					int fifo_index_start)
{
	struct pmic_pon_log_entry entry;
	int ret;
	int i;
	int index;

	for (i = 0; i < pon_dev->log_max_entries; i++) {
		index = fifo_index_start + i * FIFO_ENTRY_SIZE;
		ret = pmic_pon_log_read_entry(pon_dev, index, &entry);
		if (ret < 0)
			return ret;

		if (entry.state == 0 && entry.event == 0 &&
		    entry.data1 == 0 && entry.data0 == 0)
			continue;

		pon_dev->log[pon_dev->log_len++] = entry;
	}

	return 0;
}

static int pmic_pon_log_parse(struct pmic_pon_log_dev *pon_dev)
{
	int ret;
	int fifo_index_start;
	int fifo_index_end;

	/*
	 * Calculate the FIFO start index from the end index assuming that the
	 * FIFO is full.
	 */
	ret = pmic_pon_log_get_fifo_end(pon_dev, &fifo_index_end);
	if (ret < 0)
		return ret;

	fifo_index_start = fifo_index_end
				- pon_dev->log_max_entries * FIFO_ENTRY_SIZE;
	if (fifo_index_start < 0)
		fifo_index_start += FIFO_SIZE * pon_dev->sdam_fifo_count;

	ret = pmic_pon_log_collect_entries(pon_dev, fifo_index_start);
	if (ret < 0)
		return ret;

	sort_and_push_machine_state(pon_dev);

	return 0;
}

static int pmic_pon_log_get_nvmem_count(struct platform_device *pdev)
{
	int ret;

	ret = of_count_phandle_with_args(pdev->dev.of_node, "nvmem", NULL);
	if (ret < 0) {
		if (ret != -EPROBE_DEFER)
			dev_err(&pdev->dev, "failed to get nvmem count, ret=%d\n",
				ret);
		return ret;
	}

	if (ret == 0) {
		dev_err(&pdev->dev, "nvmem property empty\n");
		return -EINVAL;
	}

	return ret;
}

static struct nvmem_device *pmic_pon_log_get_nvmem_device(
		struct platform_device *pdev, int index)
{
	char buf[12] = "";
	struct nvmem_device *nvmem;

	scnprintf(buf, ARRAY_SIZE(buf), "pon_log%d", index);
	nvmem = devm_nvmem_device_get(&pdev->dev, buf);
	if (IS_ERR(nvmem) && index == 0 && PTR_ERR(nvmem) != -EPROBE_DEFER)
		nvmem = devm_nvmem_device_get(&pdev->dev, "pon_log");

	return nvmem;
}

static int pmic_pon_log_init_nvmem(struct platform_device *pdev,
				   struct pmic_pon_log_dev *pon_dev)
{
	int ret;
	int i;
	struct nvmem_device *nvmem;

	ret = pmic_pon_log_get_nvmem_count(pdev);
	if (ret < 0)
		return ret;

	pon_dev->nvmem_count = ret;

	pon_dev->nvmem = devm_kcalloc(&pdev->dev, pon_dev->nvmem_count,
				      sizeof(*pon_dev->nvmem), GFP_KERNEL);
	if (!pon_dev->nvmem)
		return -ENOMEM;

	for (i = 0; i < pon_dev->nvmem_count; i++) {
		nvmem = pmic_pon_log_get_nvmem_device(pdev, i);
		if (IS_ERR(nvmem)) {
			ret = PTR_ERR(nvmem);
			if (ret != -EPROBE_DEFER)
				dev_err(&pdev->dev,
					"failed to get nvmem device %d, ret=%d\n",
					i, ret);
			return ret;
		}

		pon_dev->nvmem[i] = nvmem;
	}

	return 0;
}

static int pmic_pon_log_prepare_storage(struct pmic_pon_log_dev *pon_dev)
{
	u8 reg = 0;
	int ret;

	ret = nvmem_device_read(pon_dev->nvmem[0], REG_SDAM_COUNT, 1, &reg);
	if (ret < 0)
		return ret;
	pon_dev->sdam_fifo_count = reg + 1;

	if (pon_dev->sdam_fifo_count > pon_dev->nvmem_count) {
		dev_err(pon_dev->dev,
			"Missing nvmem handles; found %d, expected %d\n",
			pon_dev->nvmem_count, pon_dev->sdam_fifo_count);
		return -ENODEV;
	}

	pon_dev->log_max_entries = FIFO_SIZE * pon_dev->sdam_fifo_count
				 / FIFO_ENTRY_SIZE;
	pon_dev->log = devm_kcalloc(pon_dev->dev, pon_dev->log_max_entries,
				    sizeof(*pon_dev->log), GFP_KERNEL);
	if (!pon_dev->log)
		return -ENOMEM;

	return 0;
}

static int pmic_pon_log_probe(struct platform_device *pdev)
{
	struct pmic_pon_log_dev *pon_dev;
	int ret;

	pon_dev = devm_kzalloc(&pdev->dev, sizeof(*pon_dev), GFP_KERNEL);
	if (!pon_dev)
		return -ENOMEM;
	pon_dev->dev = &pdev->dev;

	ret = pmic_pon_log_init_nvmem(pdev, pon_dev);
	if (ret < 0)
		return ret;

	ret = pmic_pon_log_prepare_storage(pon_dev);
	if (ret < 0)
		return ret;

	platform_set_drvdata(pdev, pon_dev);

	nvmem_pmic_info_flag = 1;
	ret = pmic_pon_log_parse(pon_dev);
	if (ret < 0)
		dev_err(&pdev->dev, "PMIC PON log parsing failed, ret=%d\n",
			ret);

	return ret;
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0)
static void pmic_pon_log_remove(struct platform_device *pdev)
{
	dev_err(&pdev->dev, "PMIC monitor remove\n");
}
#else
static int pmic_pon_log_remove(struct platform_device *pdev)
{
	dev_err(&pdev->dev, "PMIC monitor remove\n");
	return 0;
}
#endif

static const struct of_device_id pmic_pon_log_of_match[] = {
	{ .compatible = "oplus,pmic-monitor-log" },
	{}
};
MODULE_DEVICE_TABLE(of, pmic_pon_log_of_match);

static struct platform_driver pmic_pon_log_driver = {
	.driver = {
		.name = "oplusi-pmic-monitor",
		.of_match_table	= of_match_ptr(pmic_pon_log_of_match),
	},
	.probe = pmic_pon_log_probe,
	.remove = pmic_pon_log_remove,
};

int __init pmic_pon_log_driver_init(void)
{
	return platform_driver_register(&pmic_pon_log_driver);
}

// void __exit pmic_pon_log_driver_exit(void)
// {
// 	platform_driver_unregister(&pmic_pon_log_driver);
// }

MODULE_DESCRIPTION("OPLUS PMIC monitor driver");
MODULE_LICENSE("GPL v2");

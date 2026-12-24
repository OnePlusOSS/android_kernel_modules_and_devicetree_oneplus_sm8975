/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2014-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_COMPAT_H_
#define _CAM_COMPAT_H_

#include <linux/version.h>
#include <linux/platform_device.h>
#include <linux/component.h>
#include <linux/iommu.h>
#if KERNEL_VERSION(6, 18, 20) <= LINUX_VERSION_CODE && \
	IS_ENABLED(CONFIG_SPECTRA_QCOM_IOMMU_FAULT_HANDLER)
#include <linux/qcom-iommu-util.h>
#endif
#if KERNEL_VERSION(6, 2, 0) <= LINUX_VERSION_CODE
#include <linux/firmware/qcom/qcom_scm.h>
#else
#include <linux/qcom_scm.h>
#endif
#include <linux/list_sort.h>
#if KERNEL_VERSION(6, 1, 0) > LINUX_VERSION_CODE
#include <linux/dma-iommu.h>
#endif
#include <linux/spi/spi.h>
#include <linux/dma-fence.h>
#include <linux/i3c/device.h>

#include "cam_csiphy_dev.h"
#include "cam_cpastop_hw.h"
#include "cam_smmu_api.h"

#ifdef CONFIG_SPECTRA_SECURE_CAMERA_25
#include <smmu-proxy/linux/qti-smmu-proxy.h>
#endif

#if IS_REACHABLE(CONFIG_SPECTRA_DMA_MAP_ATTRS)
#include <linux/qcom-dma-mapping.h>
#endif

#if LINUX_VERSION_CODE < KERNEL_VERSION(5, 10, 0)
#include <linux/ion.h>
#include <linux/msm_ion.h>
#define VFL_TYPE_VIDEO VFL_TYPE_GRABBER
#endif

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 13, 0)
MODULE_IMPORT_NS("DMA_BUF");
#elif LINUX_VERSION_CODE >= KERNEL_VERSION(5, 18, 0)
MODULE_IMPORT_NS(DMA_BUF);
#endif

#ifdef CONFIG_SPECTRA_SECURE_MINK_API
#include <linux/IClientEnv.h>
#include <linux/ITrustedCameraDriver.h>
#include <linux/CTrustedCameraDriver.h>
#endif

#if IS_REACHABLE(CONFIG_INTERCONNECT_QCOM)
#include <linux/interconnect.h>
#endif

#if IS_REACHABLE(CONFIG_DMABUF_HEAPS)
#ifdef CONFIG_ARCH_QTI_VM
#include <linux/dma-heap.h>
#if KERNEL_VERSION(6, 5, 0) <= LINUX_VERSION_CODE
/* Comment out logic that depends on memory team's change temporary */
// #include <linux/qcom_tvm_heap.h>
#else
#include <linux/qcom_tui_heap.h>
#endif
#endif
#endif

#if (KERNEL_VERSION(6, 7, 0) <= LINUX_VERSION_CODE)
#define CAM_SUBDEV_NAME_SIZE 32
#else
#define CAM_SUBDEV_NAME_SIZE V4L2_SUBDEV_NAME_SIZE
#endif

#define IS_CSF25(x, y) ((((x) == 2) && ((y) == 5)) ? 1 : 0)

#define QCOM_SCM_CAMERA_MAX_QOS_CNT 20
struct cam_scm_camera_qos {
	u32 offset;
	u32 val;
};

struct cam_fw_alloc_info {
	struct device *fw_dev;
	void          *fw_kva;
	uint32_t       fw_id;
	uint64_t       fw_hdl;
};

#if KERNEL_VERSION(7, 0, 0) <= LINUX_VERSION_CODE
#define cam_i3c_xfer struct i3c_xfer
#else
#define cam_i3c_xfer struct i3c_priv_xfer
#endif

int cam_reserve_icp_fw(struct cam_fw_alloc_info *icp_fw, size_t fw_length);
void cam_unreserve_icp_fw(struct cam_fw_alloc_info *icp_fw, size_t fw_length);
void cam_cpastop_scm_write(struct cam_cpas_hw_errata_wa *errata_wa);
int cam_update_camnoc_qos_settings(uint32_t use_case_id,
	uint32_t num_arg, struct cam_scm_camera_qos *scm_buf);
int cam_ife_notify_safe_lut_scm(bool safe_trigger);
int camera_component_match_add_drivers(struct device *master_dev,
	struct component_match **match_list);
int cam_csiphy_notify_secure_mode(struct csiphy_device *csiphy_dev,
	bool protect, int32_t offset, bool is_shutdown);
bool cam_is_mink_api_available(void);
void cam_free_clear(const void *);
void cam_check_iommu_faults(struct iommu_domain *domain,
	struct cam_smmu_pf_info *pf_info);
inline int cam_get_ddr_type(void);
int cam_compat_util_get_dmabuf_va(struct dma_buf *dmabuf, uintptr_t *vaddr);
void cam_compat_util_put_dmabuf_va(struct dma_buf *dmabuf, void *vaddr);
struct sg_table *cam_compat_dmabuf_map_attach(
	struct dma_buf_attachment *attach, enum dma_data_direction dma_dir);
void cam_compat_dmabuf_unmap_attach(struct dma_buf_attachment *attach,
	struct sg_table *table, enum dma_data_direction dma_dir);
void cam_smmu_util_iommu_custom(struct device *dev,
	dma_addr_t discard_start, size_t discard_length);

const struct device *cam_cpas_get_rsc_dev_for_drv(uint32_t index);

int cam_cpas_start_drv_for_dev(const struct device *dev);

int cam_cpas_stop_drv_for_dev(const struct device *dev);

int cam_cpas_drv_channel_switch_for_dev(const struct device *dev);

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 15, 0)
int cam_req_mgr_ordered_list_cmp(void *priv,
	const struct list_head *head_1, const struct list_head *head_2);
#else
int cam_req_mgr_ordered_list_cmp(void *priv,
	struct list_head *head_1, struct list_head *head_2);
#endif

long cam_dma_buf_set_name(struct dma_buf *dmabuf, const char *name);

#if KERNEL_VERSION(5, 18, 0) <= LINUX_VERSION_CODE
void cam_eeprom_spi_driver_remove(struct spi_device *sdev);
#else
int cam_eeprom_spi_driver_remove(struct spi_device *sdev);
#endif

int cam_compat_util_get_irq(struct cam_hw_soc_info *soc_info);

bool cam_secure_get_vfe_fd_port_config(void);

int cam_smmu_fetch_csf_version(struct cam_csf_version *csf_version);

void cam_update_dma_map_attributes(struct dma_buf_attachment *attach,
	uint8_t attr_mask);

unsigned long cam_get_dma_map_attributes(struct dma_buf_attachment *attach);

size_t cam_align_dma_buf_size(size_t len);

#ifdef CONFIG_SPECTRA_QULTIVATE_API
int cam_get_subpart_info(uint32_t *part_info, uint32_t max_num_cam);
#endif

int cam_iommu_map(struct iommu_domain *domain,
	size_t firmware_start, phys_addr_t fw_hdl, size_t firmware_len,
	int prot);

ssize_t cam_iommu_map_sg(struct iommu_domain *domain,
	dma_addr_t iova_start, struct scatterlist *sgl, uint64_t orig_nents,
	int prot);

int16_t cam_get_gpio_counts(struct cam_hw_soc_info *soc_info);

uint16_t cam_get_named_gpio(struct cam_hw_soc_info *soc_info,
	int index);

void cam_compat_delete_timer_sync(struct timer_list *sync_timer);

#if IS_REACHABLE(CONFIG_INTERCONNECT_QCOM)
inline struct icc_path *cam_icc_get_path(struct device *dev,
	const int src_id, const int dst_id, const char *path_name, bool use_path_name);
#endif
void cam_hrtimer_setup(struct hrtimer *on_timer,
	struct hrtimer *off_timer,
	enum hrtimer_restart (*timer_func_on)(struct hrtimer *timer),
	enum hrtimer_restart (*timer_func_off)(struct hrtimer *timer));

void __iomem *cam_compat_ioremap(bool mem_block_rw_prop,
	unsigned long mem_block_start,
	unsigned long mem_block_size);

#if IS_REACHABLE(CONFIG_DMABUF_HEAPS)
#ifdef CONFIG_ARCH_QTI_VM
void *cam_mem_heap_add_kernel_pool(struct dma_heap *heap, size_t size);

void cam_mem_heap_remove_kernel_pool(void *handle);
#endif
#endif

/**
 * cam_in_interrupt_context() - Check if currently in interrupt context
 *
 * This wrapper handles the deprecation of in_irq() in kernel 6.19+.
 * - < 6.19: Uses in_irq()
 * - >= 6.19: Uses in_hardirq()
 *
 * Return: true if in interrupt context, false otherwise
 */
bool cam_in_interrupt_context(void);

/**
 * cam_compat_dma_fence_signal_locked() - Signal a DMA fence
 * @fence: The fence to signal
 *
 * Wraps DMA fence signaling API to handle changes across kernel versions.
 * - < 7.0.0: Uses dma_fence_signal_locked() returning int
 * - >= 7.0.0: Uses dma_fence_check_and_signal_locked() returning bool
 *
 * This wrapper always returns int for backward compatibility.
 *
 * Return: 0 on success, negative value if already signaled
 */
int cam_compat_dma_fence_signal_locked(struct dma_fence *fence);

/**
 * cam_compat_i3c_device_do_xfers() - Perform I3C transfers
 * @dev: I3C device
 * @xfers: Array of transfer descriptors
 * @nxfers: Number of transfers
 *
 * Wraps i3c_device_do_priv_xfers()/i3c_device_do_xfers() to handle API
 * change in kernel 7.0.0+.
 * - < 7.0.0: Uses struct i3c_priv_xfer and i3c_device_do_priv_xfers()
 * - >= 7.0.0: Uses struct i3c_xfer and i3c_device_do_xfers() with I3C_SDR mode
 *
 * Return: 0 on success, negative error code on failure
 */
int cam_compat_i3c_device_do_xfers(struct i3c_device *dev,
	cam_i3c_xfer *xfers, int nxfers);

/**
 * cam_compat_iommu_set_fault_handler() - Set IOMMU fault handler
 *
 * Wraps iommu_set_fault_handler / qcom_iommu_set_fault_handler depending on
 * kernel version.
 */
void cam_compat_iommu_set_fault_handler(struct iommu_domain *domain,
	iommu_fault_handler_t handler, void *token);

#endif /* _CAM_COMPAT_H_ */

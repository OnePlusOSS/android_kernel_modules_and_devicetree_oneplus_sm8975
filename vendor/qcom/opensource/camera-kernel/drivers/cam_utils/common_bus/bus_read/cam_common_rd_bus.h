/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */


#ifndef _CAM_COMMON_RD_BUS_H_
#define _CAM_COMMON_RD_BUS_H_

#include "cam_defs.h"

/* RD bus limits */
#define CAM_COMMON_BUS_IN_MAX             10
#define CAM_COMMON_RD_BUS_CONS_ERR_MAX    32
#define CAM_COMMON_RD_BUS_DEBUG_MAX       2
#define CAM_COMMON_RD_BUS_PAYLOAD_MAX     128
#define CAM_COMMON_RD_BUS_MAX_PASSES      2
#define CAM_COMMON_RD_BUS_MAX_IRQ_REG     4

/*
 * struct cam_common_rd_bus_irq_status:
 *
 * @Brief:                 Structure for irq status
 * @is_error:              Flag to indicate if error                 --Output
 * @error_type:            Type of error                             --Output
 * @is_rup:                Is RUP IRQ                                --Output
 * @is_buf_done:           Is buf done IRQ                           --Output
 * @buf_done_client:       resource on which buf done is signalled   --Output
 * @violation_client:      resource on which violation occurred      --Output
 */
struct cam_common_rd_bus_irq_status {
	uint32_t is_error;
	uint32_t error_type;
	uint32_t is_rup;
	uint32_t is_buf_done;
	uint32_t buf_done_client;
	uint32_t violation_client;
};

/*
 * struct cam_common_rd_bus_th_payload:
 *
 * @Brief:                 Structure for top half payload
 * @list:                  List entry for payload management
 * @irq_status0:           IRQ status register 0
 * @irq_status1:           IRQ status register 1
 * @cons_violation_status: Constraint violation status register
 * @ccif_violation_status: CCIF violation status register
 */
struct cam_common_rd_bus_th_payload {
	struct list_head               list;
	uint32_t                       irq_status0;
	uint32_t                       irq_status1;
	uint32_t                       cons_violation_status;
	uint32_t                       ccif_violation_status;
};

/*
 * typedef CAM_COMMON_RD_BUS_TOP_HALF:
 *
 * @Brief: Function pointer type for top half handler
 */
typedef int (*CAM_COMMON_RD_BUS_TOP_HALF)(uint32_t *bus_hdl,
	void **th_payload);

/*
 * typedef CAM_COMMON_RD_BUS_BOTTOM_HALF:
 *
 * @Brief: Function pointer type for bottom half handler
 */
typedef int (*CAM_COMMON_RD_BUS_BOTTOM_HALF)(uint32_t *bus_hdl,
	void *th_payload,
	struct cam_common_rd_bus_irq_status *irq_info);

/*
 * enum common_rd_bus_capabilities:
 *
 * @Brief: Enumeration of read bus capabilities
 * @CAM_COMMON_RD_BUS_GO_CMD: Support for GO command
 * @CAM_COMMON_RD_BUS_AI_SUPPORT: Support for AI features
 * @CAM_COMMON_RD_BUS_UNALIGNED_XINIT: Support for unaligned X initialization
 * @CAM_COMMON_RD_BUS_CATMAP_SUPPORT: Support for category map
 * @CAM_COMMON_RD_BUS_CONTEXT_ID_SUPPORT: Support for CONTEXT_ID field in
 *     CLIENT_x_CCIF_META_DATA register BIT[21:18]. When set in core_caps.cap_mask,
 *     cam_common_rd_bus_streamcfg_update() programs the context_id supplied by
 *     user-space via cam_common_rd_planar_stream_cfg.context_id into the register.
 */
enum common_rd_bus_capabilities {
	CAM_COMMON_RD_BUS_GO_CMD = 1,
	CAM_COMMON_RD_BUS_AI_SUPPORT,
	CAM_COMMON_RD_BUS_UNALIGNED_XINIT,
	CAM_COMMON_RD_BUS_CATMAP_SUPPORT,
	CAM_COMMON_RD_BUS_CONTEXT_ID_SUPPORT,
};

/*
 * enum common_rd_bus_error_types:
 *
 * @Brief:                 Enumeration of read bus error types
 * @CAM_COMMON_RD_BUS_ERROR_VIOLATON: General bus violation error
 * @CAM_COMMON_RD_BUS_CONS_VIOLATION: Constraint violation error
 * @CAM_COMMON_RD_BUS_IPCC_DATA_ERROR: IPCC data error
 * @CAM_COMMON_RD_BUS_IPCC_ADDR_ERROR: IPCC address error
 */
enum common_rd_bus_error_types {
	CAM_COMMON_RD_BUS_ERROR_VIOLATON = 1,
	CAM_COMMON_RD_BUS_CONS_VIOLATION,
	CAM_COMMON_RD_BUS_IPCC_DATA_ERROR,
	CAM_COMMON_RD_BUS_IPCC_ADDR_ERROR
};

/*
 * enum common_rd_bus_addr_types:
 *
 * @Brief: Enumeration of read bus address types
 * @CAM_COMMON_RD_BUS_IMAGE_ADDR: Image address
 * @CAM_COMMON_RD_BUS_UBWC_META_ADDR: UBWC metadata address
 */
enum common_rd_bus_addr_types {
	CAM_COMMON_RD_BUS_IMAGE_ADDR = 1,
	CAM_COMMON_RD_BUS_UBWC_META_ADDR,
};


/*
 * struct cam_common_rd_bus_reg_offset_common:
 *
 * @Brief:                 Common registers across all BUS Clients
 * @hw_version:            Hardware version register offset
 * @irq_mask0:             IRQ mask register 0 offset
 * @irq_mask1:             IRQ mask register 1 offset
 * @irq_clr0:              IRQ clear register 0 offset
 * @irq_clr1:              IRQ clear register 1 offset
 * @irq_status0:           IRQ status register 0 offset
 * @irq_status1:           IRQ status register 1 offset
 * @irq_cmd:               IRQ command register offset
 * @input_if_cmd:          Input interface command register offset
 * @irq_set0:              IRQ set register 0 offset
 * @irq_set1:              IRQ set register 1 offset
 * @misr_reset:            MISR reset register offset
 * @iso_cfg:               Isochronous configuration register offset
 * @iso_seed:              Isochronous seed register offset
 * @test_bus_ctrl:         Test bus control register offset
 * @cons_violation_status: Constraint violation status register offset
 * @ccif_violation_status: CCIF violation status register offset
 * @dmi_cfg:               DMI configuration register offset
 * @dmi_lut_cfg:           DMI LUT configuration register offset
 * @dmi_data:              DMI data register offset
 * @query_version:         Query version register offset
 * @query_info:            Query information register offset
 */
struct cam_common_rd_bus_reg_offset_common {
	uint32_t hw_version;
	uint32_t irq_mask0;
	uint32_t irq_mask1;
	uint32_t irq_clr0;
	uint32_t irq_clr1;
	uint32_t irq_status0;
	uint32_t irq_status1;
	uint32_t irq_cmd;
	uint32_t input_if_cmd;
	uint32_t irq_set0;
	uint32_t irq_set1;
	uint32_t misr_reset;
	uint32_t iso_cfg;
	uint32_t iso_seed;
	uint32_t test_bus_ctrl;
	uint32_t cons_violation_status;
	uint32_t ccif_violation_status;
	uint32_t dmi_cfg;
	uint32_t dmi_lut_cfg;
	uint32_t dmi_data;
	uint32_t query_version;
	uint32_t query_info;
};

/*
 * struct cam_common_rd_bus_reg_offset_bus_client:
 *
 * @Brief:                 Register offsets for BUS Clients
 * @core_cfg:              Core configuration register offset
 * @ccif_meta:             CCIF metadata register offset
 * @image_addr:            Image address register offset
 * @width:                 Width register offset
 * @height:                Height register offset
 * @stride:                Stride register offset
 * @unpacker_cfg:          Unpacker configuration register offset
 * @ubwc_addr:             UBWC address register offset
 * @ubwc_stride:           UBWC stride register offset
 * @ubwc_mode_cfg0:        UBWC mode configuration 0 register offset
 * @ubwc_mode_cfg1:        UBWC mode configuration 1 register offset
 * @lat_buff_alloc:        Latency buffer allocation register offset
 * @ubwc_lat_buf_alloc:    UBWC latency buffer allocation register offset
 * @misr_cfg0:             MISR configuration 0 register offset
 * @misr_cfg1:             MISR configuration 1 register offset
 * @misr_rd_val:           MISR read value register offset
 * @sys_cache:             System cache register offset
 * @buffer_cfg:            Buffer configuration register offset
 * @addr_cfg:              Address configuration register offset
 * @debug_cfg:             Debug configuration register offset
 * @debug_status0:         Debug status 0 register offset
 * @debug_status1:         Debug status 1 register offset
 */
struct cam_common_rd_bus_reg_offset_bus_client {
	uint32_t core_cfg;
	uint32_t ccif_meta;
	uint32_t image_addr;
	uint32_t width;
	uint32_t height;
	uint32_t stride;
	uint32_t unpacker_cfg;
	uint32_t ubwc_addr;
	uint32_t ubwc_stride;
	uint32_t ubwc_mode_cfg0;
	uint32_t ubwc_mode_cfg1;
	uint32_t lat_buff_alloc;
	uint32_t ubwc_lat_buf_alloc;
	uint32_t misr_cfg0;
	uint32_t misr_cfg1;
	uint32_t misr_rd_val;
	uint32_t sys_cache;
	uint32_t buffer_cfg;
	uint32_t addr_cfg;
	uint32_t debug_cfg;
	uint32_t debug_status0;
	uint32_t debug_status1;
};


/*
 * struct cam_common_rd_bus_client_hw_caps:
 *
 * @Brief:                  Structure holding the client caps
 * @linear_max_width:       Maximum width supported by client for linear format
 * @linear_max_height:      Maximum height supported by client for linear format
 * @ubwc_max_width:         Maximum width supported by client for ubwc format
 * @ubwc_max_height:        Maximum height supported by client for ubwc format
 * @mid:                    MID array
 * @num_mid:                Count of MIDs
 * @is_ubwc_supported:      Flag to indicate if UBWC is supported
 * @ica_preset:             Flag to indicate if ICA is present
 * @msf_meta_fetch_disable: Flag to indicate if ms_meta_fetch is disabled
 * @sys_cache_hint:         Flag to indicate if sys cache hint is supported
 * @supported_formats:      Bitmap of supported formats
 * @supported_ubwc_formats: Bitmap of supported UBWC formats
 */
struct cam_common_rd_bus_client_hw_caps {
	uint32_t                                 linear_max_width;
	uint32_t                                 linear_max_height;
	uint32_t                                 ubwc_max_width;
	uint32_t                                 ubwc_max_height;
	uint32_t                                *mid;
	uint32_t                                 num_mid;
	bool                                     is_ubwc_supported;
	bool                                     ica_preset;
	bool                                     msf_meta_fetch_disable;
	bool                                     sys_cache_hint;
	uint64_t                                 supported_formats;
	uint64_t                                 supported_ubwc_formats;
};

/*
 * struct cam_common_rd_bus_res_hw_info:
 *
 * @Brief:                  Resource information
 * @csl_res:                CSL port ID
 * @max_num_planes:         Maximum number of planes supported for resource
 * @rm_idx:                 RM index array for planes
 * @latency_buf_alloc:      RM latency buffer alloc (OT)
 * @meta_latency_buf_alloc: RM ubwc meta latency buffer alloc (OT)
 */
struct cam_common_rd_bus_res_hw_info {
	uint32_t                                 csl_res;
	uint32_t                                 max_num_planes;
	uint32_t                                 rm_idx[CAM_PACKET_MAX_PLANES];
	uint32_t                                 latency_buf_alloc[CAM_PACKET_MAX_PLANES];
	uint32_t                                 meta_latency_buf_alloc;
};

/*
 * struct cam_common_rd_bus_constraint_error_info:
 *
 * @Brief:                 Structure for constraint error information
 * @bitmask:               Bitmask to identify the error
 * @error_description:     Description of the error
 */
struct cam_common_rd_bus_constraint_error_info {
	uint32_t  bitmask;
	char     *error_description;
};

/*
 * struct cam_common_rd_bus_core_hw_caps:
 *
 * @Brief:                 Structure holding the core caps
 * @valid_rm_client_mask:  Bit mask indicating valid read masters
 * @cap_mask:              Bus top level capability mask
 */
struct cam_common_rd_bus_core_hw_caps {
	uint64_t  valid_rm_client_mask;
	uint64_t  cap_mask;
};

/*
 * struct cam_common_rd_bus_shift_mask_info:
 *
 * @Brief:                              Structure for shift and mask information
 * @cons_violation_bit:                 Bit position for constraint violation
 * @ccif_violation_bit:                 Bit position for CCIF violation
 * @rup_done_bit:                       Bit position for RUP done
 * @ica_en_shift:                       Shift for ICA enable field
 * @go_cmd_shift:                       Shift for GO command field
 * @pwr_iso_bpp_sel_shift:              Shift for power isolation BPP select field
 * @pwr_iso_bpp_sel_mask:               Mask for power isolation BPP select field
 * @pwr_iso_bpp_patgen_shift:           Shift for power isolation BPP pattern generation field
 * @pwr_iso_bpp_patgen_mask:            Mask for power isolation BPP pattern generation field
 * @pwr_iso_en_shift:                   Shift for power isolation enable field
 * @test_bus_internal_sel_shift:        Shift for test bus internal select field
 * @test_bus_internal_sel_mask:         Mask for test bus internal select field
 * @test_bus_client_sel_shift:          Shift for test bus client select field
 * @test_bus_client_sel_mask:           Mask for test bus client select field
 * @test_bus_en_shift:                  Shift for test bus enable field
 * @client_en_bit:                      Bit position for client enable
 * @client_cons_en_bit:                 Bit position for client constraint enable
 * @stripe_loc_en_shift:                Shift for stripe location enable field
 * @stripe_loc_en_mask:                 Mask for stripe location enable field
 * @pix_pattern_en_shift:               Shift for pixel pattern enable field
 * @pix_pattern_en_mask:                Mask for pixel pattern enable field
 * @mode_shift:                         Shift for mode field
 * @mode_mask:                          Mask for mode field
 * @alignment_bit:                      Bit position for alignment
 * @ubwc_en_bit:                        Bit position for UBWC enable
 * @ubwc_ver_shift:                     Shift for UBWC version field
 * @ubwc_ver_mask:                      Mask for UBWC version field
 * @ubwc_format_shift:                  Shift for UBWC format field
 * @ubwc_format_mask:                   Mask for UBWC format field
 * @ubwc_bankspread_en_shift:           Shift for UBWC bank spread enable field
 * @ubwc_8channel_en_shift:             Shift for UBWC 8 channel enable field
 * @ubwc_highestbank_en_shift:          Shift for UBWC highest bank enable field
 * @ubwc_highestbank_lv1_en_shift:      Shift for UBWC highest bank level 1 enable field
 * @ubwc_highestbank_lv2_en_shift:      Shift for UBWC highest bank level 2 enable field
 * @ubwc_highestbank_lv3_en_shift:      Shift for UBWC highest bank level 3 enable field
 * @ubwc_highestbank_val_shift:         Shift for UBWC highest bank value field
 * @ubwc_highestbank_val_mask:          Mask for UBWC highest bank value field
 * @misr_en_bit:                        Bit position for MISR enable
 * @misr_samp_mode_shift:               Shift for MISR sample mode field
 * @misr_samp_mode_mask:                Mask for MISR sample mode field
 * @syscache_alloc_shift:               Shift for system cache allocation field
 * @syscache_alloc_mask:                Mask for system cache allocation field
 * @syscache_trtype_shift:              Shift for system cache transaction type field
 * @syscache_trtype_mask:               Mask for system cache transaction type field
 * @syscache_index_shift:               Shift for system cache index field
 * @syscache_index_mask:                Mask for system cache index field
 * @syscache_min_foot_print_bit:        Bit position for system cache minimum footprint
 * @x_init_shift:                       Shift for X initialization field
 * @x_init_mask:                        Mask for X initialization field
 * @y_init_shift:                       Shift for Y initialization field
 * @y_init_mask:                        Mask for Y initialization field
 * @debug_status_0_sel_shift:           Shift for debug status 0 select field
 * @debug_status_0_sel_mask:            Mask for debug status 0 select field
 * @debug_status_1_sel_shift:           Shift for debug status 1 select field
 * @debug_status_1_sel_mask:            Mask for debug status 1 select field
 * @context_id_shift:                   Shift for CONTEXT_ID field in CCIF_META_DATA
 *                                      (BIT[21:18] => shift = 18). Only valid when
 *                                      CAM_COMMON_RD_BUS_CONTEXT_ID_SUPPORT is set
 *                                      in core_caps.cap_mask.
 * @context_id_mask:                    Mask for CONTEXT_ID field (4-bit field => 0xF).
 */
struct cam_common_rd_bus_shift_mask_info {
	uint32_t cons_violation_bit;
	uint32_t ccif_violation_bit;
	uint32_t rup_done_bit;
	uint32_t ica_en_shift;
	uint32_t go_cmd_shift;
	uint32_t pwr_iso_bpp_sel_shift;
	uint32_t pwr_iso_bpp_sel_mask;
	uint32_t pwr_iso_bpp_patgen_shift;
	uint32_t pwr_iso_bpp_patgen_mask;
	uint32_t pwr_iso_en_shift;
	uint32_t test_bus_internal_sel_shift;
	uint32_t test_bus_internal_sel_mask;
	uint32_t test_bus_client_sel_shift;
	uint32_t test_bus_client_sel_mask;
	uint32_t test_bus_en_shift;
	uint32_t client_en_bit;
	uint32_t client_cons_en_bit;
	uint32_t stripe_loc_en_shift;
	uint32_t stripe_loc_en_mask;
	uint32_t pix_pattern_en_shift;
	uint32_t pix_pattern_en_mask;
	uint32_t mode_shift;
	uint32_t mode_mask;
	uint32_t alignment_bit;
	uint32_t ubwc_en_bit;
	uint32_t ubwc_ver_shift;
	uint32_t ubwc_ver_mask;
	uint32_t ubwc_format_shift;
	uint32_t ubwc_format_mask;
	uint32_t ubwc_bankspread_en_shift;
	uint32_t ubwc_8channel_en_shift;
	uint32_t ubwc_highestbank_en_shift;
	uint32_t ubwc_highestbank_lv1_en_shift;
	uint32_t ubwc_highestbank_lv2_en_shift;
	uint32_t ubwc_highestbank_lv3_en_shift;
	uint32_t ubwc_highestbank_val_shift;
	uint32_t ubwc_highestbank_val_mask;
	uint32_t misr_en_bit;
	uint32_t misr_samp_mode_shift;
	uint32_t misr_samp_mode_mask;
	uint32_t syscache_alloc_shift;
	uint32_t syscache_alloc_mask;
	uint32_t syscache_trtype_shift;
	uint32_t syscache_trtype_mask;
	uint32_t syscache_index_shift;
	uint32_t syscache_index_mask;
	uint32_t syscache_min_foot_print_bit;
	uint32_t x_init_shift;
	uint32_t x_init_mask;
	uint32_t y_init_shift;
	uint32_t y_init_mask;
	uint32_t debug_status_0_sel_shift;
	uint32_t debug_status_0_sel_mask;
	uint32_t debug_status_1_sel_shift;
	uint32_t debug_status_1_sel_mask;
	uint32_t context_id_shift;
	uint32_t context_id_mask;
};

/*
 * struct cam_common_rd_bus_hw_info:
 *
 * @Brief:                 HW register info for entire Bus
 * @version:               Version of structure
 * @hw_type:               Core HW name
 * @log_type:              Log type for driver ie: CAM_ISP, CAM_ICP
 * @rd_bus_base:           Offset of bus in core
 * @common_reg:            Register offsets for common registers
 * @bus_client_reg:        Register offsets for client specific registers
 * @client_reg_base:       Client register base
 * @client_reg_size:       Size of client specific register space
 * @rd_hw_res_info:        Information of input resources
 * @client_caps:           Client specific HW capability
 * @shift_mask_info:       Shift and mask information
 * @num_cons_err:          Number of possible constraint errors
 * @cons_err:              Info of possible constraint errors
 * @num_in_res:            Number of input resources supported
 * @in_res_base:           Input base resource
 * @core_caps:             Bus top level capabilities
 * @ubwc_static_ctrl:      UBWC static ctrl
 * @irq_mask:              Default values of irq mask
 * @is_hw_query_supported: Flag to indicate if HW query is supported
 * @max_supported_passes:  Max supported passes
 * @is_res_sharing:        Flag to indicate if resource sharing is enabled
 */
struct cam_common_rd_bus_hw_info {
	uint32_t                                         version;
	char                                             hw_type[25];
	uint64_t                                         log_type;
	uint32_t                                         rd_bus_base;
	struct cam_common_rd_bus_reg_offset_common      *common_reg;
	struct cam_common_rd_bus_reg_offset_bus_client  *bus_client_reg;
	uint32_t                                         client_reg_base;
	uint32_t                                         client_reg_size;
	struct cam_common_rd_bus_res_hw_info            *rd_hw_res_info;
	struct cam_common_rd_bus_client_hw_caps          client_caps[CAM_COMMON_BUS_IN_MAX];
	struct cam_common_rd_bus_shift_mask_info        *shift_mask_info;
	uint32_t                                         num_cons_err;
	struct cam_common_rd_bus_constraint_error_info   cons_err[CAM_COMMON_RD_BUS_CONS_ERR_MAX];
	uint32_t                                         num_in_res;
	uint32_t                                         in_res_base;
	struct cam_common_rd_bus_core_hw_caps            core_caps;
	uint32_t                                         ubwc_static_ctrl;
	uint32_t                                         irq_mask[CAM_COMMON_RD_BUS_MAX_IRQ_REG];
	bool                                             is_hw_query_supported;
	uint32_t                                         max_supported_passes;
	uint32_t                                         is_res_sharing;
};

/*
 * struct cam_common_rd_bus_acquire:
 *
 * @Brief:                 Structure to acquire resource
 * @csl_res:               Resource ID to be acquired
 * @format:                Format of the acquired resource
 */
struct cam_common_rd_bus_acquire {
	uint32_t                   csl_res;
	uint32_t                   format;
};

/*
 * struct cam_common_rd_bus_plane_io_cfg:
 *
 * @Brief:                 Address information for a client
 * @valid_addr_mask:       Mask to indicate which addresses are valid
 * @image_addr:            Image IOVA address
 * @ubwc_meta_addr:        UBWC meta IOVA address
 */
struct cam_common_rd_bus_plane_io_cfg {
	uint32_t       valid_addr_mask;
	dma_addr_t     image_addr;
	dma_addr_t     ubwc_meta_addr;
};

/*
 * struct com_common_rd_bus_pass_info:
 *
 * @Brief:                 Structure holding per pass resources information
 * @num_res:               Number of resources
 * @num_stripes:           Number of stripes/passes fetched from plane
 * @csl_res:               CSL resource IDs valid for pass
 */
struct com_common_rd_bus_pass_info {
	uint32_t num_res;
	uint32_t num_stripes;
	uint32_t csl_res[CAM_COMMON_BUS_IN_MAX];
};

/*
 * struct cam_common_rd_bus_config:
 *
 * @Brief:                 Input to pass the bus configuration for a request
 * @config_blob:           Blob for the input parameters
 * @num_passes:            Config provided for num_passes                   --Output
 * @pass_res_info:         Per pass resource info derived from blob config  --Output
 */
struct cam_common_rd_bus_config {
	struct cam_common_bus_rd_blob_config   *config_blob;
	uint32_t                                num_passes;
	struct com_common_rd_bus_pass_info      pass_res_info[CAM_COMMON_RD_BUS_MAX_PASSES];
};

/*
 * struct cam_common_rd_bus_bl_update:
 *
 * @Brief:                 Structure to get buffer list update
 * @csl_res:               Resource ID
 * @num_planes:            Number of valid planes
 * @plane_io:              Per plane IOVA addresses
 * @is_stripe_based:       Flag to indicate if core is stripe based
 * @pass_idx:              Pass index for which BL are required
 * @stripe_idx:            Stripe index for which BL is required if is_stripe_based is set
 * @batch_idx:             Batch index for which BL are required
 * @cpu_addr:              Base CPU address to start writing the cmds
 * @remaining_size:        Remaining size of the cmd buffer
 * @cdm_ops:               CDM operations
 * @dump_addr:             Pointer to the dump buffer cpu address
 * @remaining_dump_size:   Remaining dump buf size
 * @size:                  Size of BL                               --Output
 */
struct cam_common_rd_bus_bl_update {
	uint32_t                               csl_res;
	uint32_t                               num_planes;
	struct cam_common_rd_bus_plane_io_cfg  plane_io[CAM_PACKET_MAX_PLANES];
	uint32_t                               is_stripe_based;
	uint32_t                               pass_idx;
	uint32_t                               stripe_idx;
	uint32_t                               batch_idx;
	uint32_t                              *cpu_addr;
	uint32_t                               remaining_size;
	struct cam_cdm_utils_ops              *cdm_ops;
	uint32_t                             **dump_addr;
	size_t                                *remaining_dump_size;
	uint32_t                               size;
};

/*
 * struct cam_common_rd_bus_client_debug:
 *
 * @Brief:                 Structure for client debug values
 * @valid_debug_val:       Count of valid debug values              --Output
 * @debug_val:             Array containing debug values            --Output
 */
struct cam_common_rd_bus_client_debug {
	uint32_t valid_debug_val;
	int debug_val[CAM_COMMON_RD_BUS_DEBUG_MAX];
};

/*
 * struct cam_common_rd_debug:
 *
 * @Brief:                 Structure for debug values
 * @csl_res:               Resource ID for which debug values are needed
 * @num_planes:            Number of planes                         --Output
 * @client_debug:          Array of client specific debug values    --Output
 */
struct cam_common_rd_debug {
	uint32_t   csl_res;
	uint32_t   num_planes;
	struct cam_common_rd_bus_client_debug client_debug[CAM_PACKET_MAX_PLANES];
};

/*
 * struct cam_common_rd_bus:
 *
 * @Brief:                 Main structure for the read bus
 * @hw_info:               Hardware information
 * @top_half_handler:      Top half IRQ handler for this instance
 * @bottom_half_handler:   Bottom half IRQ handler for this instance
 * @hw_base:               MMIO register base for this HW instance
 * @resource_acquired_mask: Mask of acquired resources
 * @ctx_list:              List of contexts
 * @th_payload:            Top half payload array
 * @payload_list:          List of payloads
 * @payload_lock:          Lock for payload list
 * @client_base:           Array storing client address base for each client
 * @hw_idx:                Index of this HW instance
 */
struct cam_common_rd_bus {
	struct cam_common_rd_bus_hw_info       *hw_info;
	CAM_COMMON_RD_BUS_TOP_HALF             top_half_handler;
	CAM_COMMON_RD_BUS_BOTTOM_HALF         bottom_half_handler;
	void __iomem                          *hw_base;
	uint64_t                               resource_acquired_mask;
	struct list_head                       ctx_list;
	struct cam_common_rd_bus_th_payload    th_payload[CAM_COMMON_RD_BUS_PAYLOAD_MAX];
	struct list_head                       payload_list;
	spinlock_t                             payload_lock;
	uint32_t                               client_base[CAM_COMMON_BUS_IN_MAX];
	uint32_t                               hw_idx;
};

/*
 * struct cam_common_rd_bus_go_cmd:
 *
 * @Brief:                 Structure to get go command
 * @cpu_addr:              Base CPU address to start writing the cmds
 * @remaining_size:        Remaining size of the cmd buffer
 * @cdm_ops:               CDM operations
 * @dump_addr:             Pointer to the dump buffer cpu address
 * @remaining_dump_size:   Remaining dump buf size
 * @size:                  Size of BL                               --Output
 */
struct cam_common_rd_bus_go_cmd {
	uint32_t                             *cpu_addr;
	uint32_t                              remaining_size;
	struct cam_cdm_utils_ops             *cdm_ops;
	uint32_t                            **dump_addr;
	size_t                               *remaining_dump_size;
	uint32_t                              size;
};

/**
 * cam_common_rd_bus_init()
 * @brief: This function will register the client for a HW and create a handle for bus config
 *         during init time, and return it.
 * @bus_info: structure storing all the information related to bus_hw
 * @hw_base:  MMIO register base address for this HW instance
 * @hw_idx:   Index of this HW instance
 *
 * @return Pointer to bus handle
 */
uint32_t *cam_common_rd_bus_init(struct cam_common_rd_bus_hw_info *bus_info,
	void __iomem *hw_base, uint32_t hw_idx);

/**
 * cam_common_rd_bus_get_handlers()
 * @brief: Returns the top and bottom half IRQ handlers for a bus instance.
 * @bus_hdl:     Handle returned by cam_common_rd_bus_init()
 * @top_half:    Output — top half handler function pointer
 * @bottom_half: Output — bottom half handler function pointer
 */
int cam_common_rd_bus_get_handlers(uint32_t *bus_hdl,
	CAM_COMMON_RD_BUS_TOP_HALF *top_half,
	CAM_COMMON_RD_BUS_BOTTOM_HALF *bottom_half);

/**
 * cam_common_rd_bus_top_acquire()
 * @brief: This function will acquire a context for bus
 * @bus_hdl:      Handle of bus
 * @ctx_id:       Context id of ctx
 *
 * @return Pointer to bus context handle
 */
uint32_t *cam_common_rd_bus_top_acquire(uint32_t *bus_hdl,
		uint32_t ctx_id);

/**
 * cam_common_rd_bus_acquire()
 * @brief: This function will acquire the resource of bus. The major functionality of this function
 *         will be to avoid multiple acquires in per-port scenarios and configuring context mask
 *         for resource
 * @bus_ctx_hdl:  Handle of bus context
 * @acquire_info: structure storing all the information related to acquire
 */
uint32_t cam_common_rd_bus_acquire(uint32_t *bus_ctx_hdl,
		struct cam_common_rd_bus_acquire *acquire_info);

/**
 * cam_common_rd_bus_get_caps()
 * @brief: For HW query enable HWs, this function will update the hw_info structure and return it.
 *         For, non-query HWs, it will just return the earlier passed structure
 * @bus_hdl:      Handle of bus
 * @acquire_info: structure storing all the information related to acquire
 */
struct cam_common_rd_bus_hw_info *cam_common_rd_bus_get_caps(uint32_t *bus_hdl);


/**
 * cam_common_rd_bus_config_update()
 * @brief: Update the internal structure according to the bus config update
 * @bus_ctx_hdl:  Handle of bus context
 * @update:       structure storing all the valid values to be updated in registers
 */
int cam_common_rd_bus_config_update(uint32_t *bus_ctx_hdl, struct cam_common_rd_bus_config *update);

/**
 * cam_common_rd_bus_get_bl_update()
 * @brief:        Create a BL for frame/stripe as indicated
 * @bus_ctx_hdl:  Handle of bus
 * @bl_update:    structure storing all the information for BL
 */
int cam_common_rd_bus_get_bl_update(uint32_t *bus_ctx_hdl,
		struct cam_common_rd_bus_bl_update *bl_update);


/**
 * cam_common_bus_get_debug_registers()
 * @brief: Fetch the values of debug registers
 * @bus_ctx_hdl:   Handle of bus context
 * @perf_cntr_val: cfg to get debug registers
 *
 * @return 0 on success, negative error code on failure
 */
int cam_common_rd_bus_get_debug_reg(uint32_t *bus_ctx_hdl, struct cam_common_rd_debug *debug_val);

/**
 * cam_common_rd_bus_go_cmd()
 * @brief:        Prepare go cmd
 * @bus_ctx_hdl:  Handle of bus context
 * @go_cmd:       go cmd to be updated
 */
int cam_common_rd_bus_go_cmd(uint32_t *bus_ctx_hdl, struct cam_common_rd_bus_go_cmd *go_cmd);

/**
 * cam_common_rd_bus_disable_all_rm()
 * @brief:        Prepare cmd to disable all RMs prior to new configuration
 * @bus_ctx_hdl:  Handle of bus context
 * @disable_cmd:  Disable cmd to be updated
 */
int cam_common_rd_bus_disable_all_rm(uint32_t *bus_ctx_hdl,
	struct cam_common_rd_bus_go_cmd *disable_cmd);
/**
 * cam_common_rd_bus_release()
 * @brief: This function will clear the bookkeeping done for csl resource
 * @bus_ctx_hdl:  Handle of bus context
 * @csl_res:      resource id
 */
int cam_common_rd_bus_release(uint32_t *bus_ctx_hdl, uint32_t csl_res);

/**
 * cam_common_rd_bus_top_release()
 * @brief: This function will release a context for bus
 * @bus_ctx_hdl:  Handle of bus context
 */
int cam_common_rd_bus_top_release(uint32_t *bus_ctx_hdl);

/**
 * cam_common_rd_bus_deinit()
 * @brief: This function will clear the bus_hdl
 * @bus_hdl: Handle for bus
 */
int cam_common_rd_bus_deinit(uint32_t *bus_hdl);

/**
 * cam_common_bus_rd_init_hw()
 * @brief: This function initializes the read bus hardware
 * @bus_hdl: Handle for bus
 */
int cam_common_bus_rd_init_hw(uint32_t *bus_hdl);

/**
 * cam_common_bus_rd_deinit_hw()
 * @brief: This function deinitializes the read bus hardware
 * @bus_hdl: Handle for bus
 */
int cam_common_bus_rd_deinit_hw(uint32_t *bus_hdl);

/**
 * cam_common_rd_bus_get_res_for_mid()
 * @brief:      Look up which CSL resource owns a given MID
 * @hw_info:    Pointer to the bus RD hw_info descriptor
 * @mid:        MID value to search for
 * @out_res_id: Output — the CSL resource ID that owns this MID
 *
 * Return: 0 on success, -ENOENT if no resource owns the given MID
 */
int cam_common_rd_bus_get_res_for_mid(
	struct cam_common_rd_bus_hw_info *hw_info,
	uint32_t mid, uint32_t *out_res_id);

#endif /* _CAM_COMMON_RD_BUS_H_ */

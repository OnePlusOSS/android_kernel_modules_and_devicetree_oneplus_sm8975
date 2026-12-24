/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef _CAM_COMMON_WR_BUS_H_
#define _CAM_COMMON_WR_BUS_H_

#include "cam_defs.h"
#include "cam_wr_bus_common_query_v1.h"

/* WR bus limits */
#define CAM_COMMON_BUS_OUT_MAX                32
#define CAM_COMMMON_WR_BUS_CONS_ERR_MAX       32
#define CAM_COMMON_WR_BUS_DEBUG_MAX           5
#define CAM_COMMON_MAX_PERF_COUNTER           8
#define CAM_COMMON_WR_BUS_PAYLOAD_MAX         128
#define CAM_COMMON_WR_BUS_MAX_PASSES          2
#define CAM_COMMON_WR_BUS_MAX_IRQ_REG         4

/*
 * KMD-private array sizes for the UBWC lookup tables. The sizes are fixed
 * by the count of the UAPI CAM_UBWC_CFA_FORMAT_*, CAM_UBWC_BPP_* and
 * CAM_UBWC_LOSSY_MODE_* values (indices into the arrays); only the HW
 * register values stored in each array are per-platform. Keep these in
 * sync if the UAPI enum sets grow.
 */
#define CAM_COMMON_WR_BUS_UBWC_CFA_FORMAT_NUM   4
#define CAM_COMMON_WR_BUS_UBWC_BPP_NUM          4
#define CAM_COMMON_WR_BUS_UBWC_LOSSY_MODE_NUM   2

enum common_wr_bus_capabilities {
	CAM_COMMON_WR_BUS_BATCH_SUPPORT = 1,
	CAM_COMMON_WR_BUS_EARLY_DONE_SUPPORT,
	CAM_COMMON_WR_BUS_FRAME_DROP_SUPPORT,
	CAM_COMMON_WR_BUS_LCA_SUPPORT,
	CAM_COMMON_WR_BUS_MC_SUPPORT,
	CAM_COMMON_WR_BUS_CONSUMED_ADDR_SUPPORT,
	CAM_COMMON_WR_BUS_FH_SUPPORT,
	CAM_COMMON_WR_BUS_BW_LIMIT_SUPPORT,
};

enum common_wr_bus_error_types {
	CAM_COMMON_WR_BUS_ERROR_VIOLATON = 1,
	CAM_COMMON_WR_BUS_CONS_VIOLATION,
	CAM_COMMON_WR_BUS_IMAGE_SIZE_VIOLATION,
	CAM_COMMON_WR_BUS_IPCC_DATA_ERROR,
	CAM_COMMON_WR_BUS_IPCC_ADDR_ERROR
};

enum common_wr_bus_addr_types {
	CAM_COMMON_WR_BUS_IMAGE_ADDR = 1,
	CAM_COMMON_WR_BUS_UBWC_META_ADDR,
	CAM_COMMON_WR_BUS_FRAME_HEADER_ADDR,
	CAM_COMMON_WR_BUS_FRAME_INCR,
};

enum common_wr_bus_debug_types {
	CAM_COMMON_WR_BUS_DUMP_LCA = 1,
	CAM_COMMON_WR_BUS_DUMP_PERF,
	CAM_COMMON_WR_BUS_DUMP_DEBUG
};

/*
 * enum cam_common_bus_packer_format - Packer format register values.
 * Values are written directly to the WM packer config register, so the
 * ordering must match the hardware encoding. HW description tables use
 * these to populate supported_pack_formats per WM client.
 */
enum cam_common_bus_packer_format {
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_128,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_8,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_8_ODD_EVEN,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_8_LSB_MSB_10,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_8_LSB_MSB_10_ODD_EVEN,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_16_10BPP,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_16_12BPP,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_16_14BPP,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_16_16BPP,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_32,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_64,
	CAM_COMMON_BUS_PACKER_FMT_TP_10,
	CAM_COMMON_BUS_PACKER_FMT_MIPI10,
	CAM_COMMON_BUS_PACKER_FMT_MIPI12,
	CAM_COMMON_BUS_PACKER_FMT_MIPI14,
	CAM_COMMON_BUS_PACKER_FMT_MIPI20,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN_32_20BPP,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN24,
	CAM_COMMON_BUS_PACKER_FMT_PLAIN48,
	CAM_COMMON_BUS_PACKER_FMT_MAX,
};

enum cam_common_wr_bus_comp_grp_type {
	CAM_COMMON_WR_BUS_COMP_GRP_0 = 0,
	CAM_COMMON_WR_BUS_COMP_GRP_1,
	CAM_COMMON_WR_BUS_COMP_GRP_2,
	CAM_COMMON_WR_BUS_COMP_GRP_3,
	CAM_COMMON_WR_BUS_COMP_GRP_4,
	CAM_COMMON_WR_BUS_COMP_GRP_5,
	CAM_COMMON_WR_BUS_COMP_GRP_6,
	CAM_COMMON_WR_BUS_COMP_GRP_7,
	CAM_COMMON_WR_BUS_COMP_GRP_8,
	CAM_COMMON_WR_BUS_COMP_GRP_9,
	CAM_COMMON_WR_BUS_COMP_GRP_MAX = 32,
};

/*
 * struct cam_common_wr_bus_th_payload:
 *
 * @Brief:                 Structure for top half payload
 * @list:                  List entry for payload management
 * @irq_status0:           IRQ status register 0
 * @irq_status1:           IRQ status register 1
 * @irq_status2:           IRQ status register 2
 * @irq_status4:           IRQ status register 4
 * @violation_status:      Violation status register
 * @image_size_violation_status: Image size violation status register
 */
struct cam_common_wr_bus_th_payload {
	struct list_head               list;
	uint32_t irq_status0;
	uint32_t irq_status1;
	uint32_t irq_status2;
	uint32_t irq_status4;
	uint32_t violation_status;
	uint32_t image_size_violation_status;
};

/*
 * struct cam_common_wr_bus_irq_status:
 *
 * @Brief:                 Structure for irq status
 * @is_error:              Flag to indicate if error                 --Output
 * @error_type:            Type of error                             --Output
 * @is_early_done:         Is early done IRQ                         --Output
 * @early_done_client:     resource on which early done is signaled  --Output
 * @violation_client:      resource on which violation occurred      --Output
 * @buf_done_client:       resource on which buffer done is signaled --Output
 * @comp_buf_done:         Composite buffer done status              --Output
 * @comp_rup_done:         Composite register update done status     --Output
 */
struct cam_common_wr_bus_irq_status {
	uint32_t is_error;
	uint32_t error_type;
	uint32_t is_early_done;
	uint32_t early_done_client;
	uint32_t violation_client;
	uint32_t buf_done_client;
	uint32_t comp_buf_done;
	uint32_t comp_rup_done;
};

/*
 * typedef CAM_COMMON_WR_BUS_TOP_HALF:
 *
 * @Brief:                 Function pointer type for top half handler
 */
typedef int (*CAM_COMMON_WR_BUS_TOP_HALF)(uint32_t *bus_hdl,
	void **th_payload);

/*
 * typedef CAM_COMMON_WR_BUS_BOTTOM_HALF:
 *
 * @Brief:                 Function pointer type for bottom half handler
 */
typedef int (*CAM_COMMON_WR_BUS_BOTTOM_HALF)(uint32_t *bus_hdl,
	void *th_payload,
	struct cam_common_wr_bus_irq_status *irq_info);

/*
 * struct cam_common_wr_bus_reg_offset_common:
 *
 * @Brief:                              Common registers across all BUS Clients
 * @hw_version:                         Hardware version register offset
 * @cgc_ovd:                            Clock gating control override register offset
 * @irq_mask0:                          IRQ mask register 0 offset
 * @irq_mask1:                          IRQ mask register 1 offset
 * @irq_mask2:                          IRQ mask register 2 offset
 * @irq_mask4:                          IRQ mask register 4 offset
 * @irq_clr0:                           IRQ clear register 0 offset
 * @irq_clr1:                           IRQ clear register 1 offset
 * @irq_clr2:                           IRQ clear register 2 offset
 * @irq_clr4:                           IRQ clear register 4 offset
 * @irq_status0:                        IRQ status register 0 offset
 * @irq_status1:                        IRQ status register 1 offset
 * @irq_status2:                        IRQ status register 2 offset
 * @irq_status4:                        IRQ status register 4 offset
 * @irq_cmd:                            IRQ command register offset
 * @frame_header_cfg:                   Frame header configuration register offset
 * @irq_set0:                           IRQ set register 0 offset
 * @irq_set1:                           IRQ set register 1 offset
 * @irq_set2:                           IRQ set register 2 offset
 * @irq_set4:                           IRQ set register 4 offset
 * @ubwc_static_ctrl:                   UBWC static control register offset
 * @iso_cfg:                            Isochronous configuration register offset
 * @violation_status:                   Violation status register offset
 * @overflow_status:                    Overflow status register offset
 * @image_violation_status:             Image violation status register offset
 * @perf_counter_base:                  Performance counter base register offset
 * @num_perf_counter:                   Number of performance counters register offset
 * @misr_cfg0:                          MISR configuration 0 register offset
 * @misr_cfg1:                          MISR configuration 1 register offset
 * @misr_cfg2:                          MISR configuration 2 register offset
 * @misr_cfg3:                          MISR configuration 3 register offset
 * @misr_rd_sel:                        MISR read select register offset
 * @misr_rst:                           MISR reset register offset
 * @misr_val:                           MISR value register offset
 * @debug_status_top_cfg:               Debug status top configuration register offset
 * @debug_status_top:                   Debug status top register offset
 * @test_bus_ctrl:                      Test bus control register offset
 * @debug_comp_buf_done_ctx0:           Debug composite buffer done context 0 register offset
 * @dmi_cfg:                            DMI configuration register offset
 * @dmi_lut_cfg:                        DMI LUT configuration register offset
 * @dmi_data:                           DMI data register offset
 * @query_version:                      Query version register offset
 * @query_info:                         Query information register offset
 * @wr_ctxt_sel:                        Write context select register offset
 * @rd_ctxt_sel:                        Read context select register offset
 */
struct cam_common_wr_bus_reg_offset_common {
	uint32_t hw_version;
	uint32_t cgc_ovd;
	uint32_t irq_mask0;
	uint32_t irq_mask1;
	uint32_t irq_mask2;
	uint32_t irq_mask4;
	uint32_t irq_clr0;
	uint32_t irq_clr1;
	uint32_t irq_clr2;
	uint32_t irq_clr4;
	uint32_t irq_status0;
	uint32_t irq_status1;
	uint32_t irq_status2;
	uint32_t irq_status4;
	uint32_t irq_cmd;
	uint32_t frame_header_cfg;
	uint32_t irq_set0;
	uint32_t irq_set1;
	uint32_t irq_set2;
	uint32_t irq_set4;
	uint32_t ubwc_static_ctrl;
	uint32_t iso_cfg;
	uint32_t violation_status;
	uint32_t overflow_status;
	uint32_t image_violation_status;
	uint32_t perf_counter_base;
	uint32_t num_perf_counter;
	uint32_t misr_cfg0;
	uint32_t misr_cfg1;
	uint32_t misr_cfg2;
	uint32_t misr_cfg3;
	uint32_t misr_rd_sel;
	uint32_t misr_rst;
	uint32_t misr_val;
	uint32_t debug_status_top_cfg;
	uint32_t debug_status_top;
	uint32_t test_bus_ctrl;
	uint32_t debug_comp_buf_done_ctx0;
	uint32_t dmi_cfg;
	uint32_t dmi_lut_cfg;
	uint32_t dmi_data;
	uint32_t query_version;
	uint32_t query_info;
	uint32_t wr_ctxt_sel;
	uint32_t rd_ctxt_sel;
};

/*
 * struct cam_common_wr_bus_reg_offset_bus_client:
 *
 * @Brief:                              Register offsets for BUS Clients
 * @core_cfg:                           Core configuration register offset
 * @image_addr:                         Image address register offset
 * @frame_incr:                         Frame increment register offset
 * @image_cfg_0:                        Image configuration 0 register offset
 * @image_cfg_1:                        Image configuration 1 register offset
 * @image_cfg_2:                        Image configuration 2 register offset
 * @packer_cfg:                         Packer configuration register offset
 * @bw_limit_cfg:                       Bandwidth limit configuration register offset
 * @frame_header_addr:                  Frame header address register offset
 * @frame_header_incr:                  Frame header increment register offset
 * @frame_header_cfg:                   Frame header configuration register offset
 * @line_done_cfg:                      Line done configuration register offset
 * @irq_subsample_period:               IRQ subsample period register offset
 * @irq_subsample_pattern:              IRQ subsample pattern register offset
 * @framedrop_period:                   Frame drop period register offset
 * @framedrop_pattern:                  Frame drop pattern register offset
 * @ubwc_meta_addr:                     UBWC metadata address register offset
 * @ubwc_meta_cfg:                      UBWC metadata configuration register offset
 * @ubwc_mode_cfg:                      UBWC mode configuration register offset
 * @ubwc_stats_ctrl:                    UBWC statistics control register offset
 * @ubwc_ctrl_2:                        UBWC control 2 register offset
 * @ubwc_threshold_lossy_0:             UBWC threshold lossy 0 register offset
 * @ubwc_threshold_lossy_1:             UBWC threshold lossy 1 register offset
 * @ubwc_threshold_lossy_2:             UBWC threshold lossy 2 register offset
 * @ubwc_offset_variance_lossy:         UBWC offset variance lossy register offset
 * @mmu_prefetch_cfg:                   MMU prefetch configuration register offset
 * @mmu_prefetch_max_offset:            MMU prefetch maximum offset register offset
 * @system_cache_cfg:                   System cache configuration register offset
 * @addr_cfg:                           Address configuration register offset
 * @ctxt_cfg:                           Context configuration register offset
 * @debug_status_cfg:                   Debug status configuration register offset
 * @debug_status_0:                     Debug status 0 register offset
 * @debug_status_1:                     Debug status 1 register offset
 * @debug_status_ctxt:                  Debug status context register offset
 * @hw_ctxt_cfg:                        Hardware context configuration register offset
 * @addr_status_0:                      Address status 0 register offset
 * @addr_status_1:                      Address status 1 register offset
 * @addr_status_2:                      Address status 2 register offset
 * @addr_status_3:                      Address status 3 register offset
 */
struct cam_common_wr_bus_reg_offset_bus_client {
	uint32_t core_cfg;
	uint32_t image_addr;
	uint32_t frame_incr;
	uint32_t image_cfg_0;
	uint32_t image_cfg_1;
	uint32_t image_cfg_2;
	uint32_t packer_cfg;
	uint32_t bw_limit_cfg;
	uint32_t frame_header_addr;
	uint32_t frame_header_incr;
	uint32_t frame_header_cfg;
	uint32_t line_done_cfg;
	uint32_t irq_subsample_period;
	uint32_t irq_subsample_pattern;
	uint32_t framedrop_period;
	uint32_t framedrop_pattern;
	uint32_t ubwc_meta_addr;
	uint32_t ubwc_meta_cfg;
	uint32_t ubwc_mode_cfg;
	uint32_t ubwc_stats_ctrl;
	uint32_t ubwc_ctrl_2;
	uint32_t ubwc_threshold_lossy_0;
	uint32_t ubwc_threshold_lossy_1;
	uint32_t ubwc_threshold_lossy_2;
	uint32_t ubwc_offset_variance_lossy;
	uint32_t mmu_prefetch_cfg;
	uint32_t mmu_prefetch_max_offset;
	uint32_t system_cache_cfg;
	uint32_t addr_cfg;
	uint32_t ctxt_cfg;
	uint32_t debug_status_cfg;
	uint32_t debug_status_0;
	uint32_t debug_status_1;
	uint32_t debug_status_ctxt;
	uint32_t hw_ctxt_cfg;
	uint32_t addr_status_0;
	uint32_t addr_status_1;
	uint32_t addr_status_2;
	uint32_t addr_status_3;
};

/*
 * struct cam_common_wr_bus_client_hw_caps:
 *
 * @Brief:                  Structure holding the client caps
 * @supported_pack_formats: Bitmap of supported packer formats
 * @pid_mask:               Producer/pipeline routing mask
 * @mid:                    MID array
 * @csl_res:                CSL resource ID this client belongs to
 * @plane_idx:              Plane index within the resource (0 for Y, 1 for UV, etc.)
 * @max_width:              Maximum width supported by client
 * @max_height:             Maximum height supported by client
 * @source_group:           Source group of the client
 * @num_mid:                Count of MIDs
 * @num_ctxt:               Number of hw contexts
 * @comp_group:             Composite group of client
 * @early_done_mask:        Early-done irq mask for the client
 * @is_ubwc_supported:      Flag to indicate if UBWC is supported
 * @mc_based:               Client is multi-context based
 * @cntxt_cfg_except:       Client requires context config exception handling
 * @ctxt_preinit:           Client needs static ctxt_cfg
 */
struct cam_common_wr_bus_client_hw_caps {
	uint64_t                                 supported_pack_formats;
	uint64_t                                 pid_mask;
	uint32_t                                *mid;
	uint32_t                                 csl_res;
	uint32_t                                 plane_idx;
	uint32_t                                 max_width;
	uint32_t                                 max_height;
	uint32_t                                 source_group;
	uint32_t                                 num_mid;
	uint32_t                                 num_ctxt;
	uint32_t                                 comp_group;
	uint32_t                                 early_done_mask;
	bool                                     is_ubwc_supported;
	bool                                     mc_based;
	bool                                     cntxt_cfg_except;
	bool                                     ctxt_preinit;
};

/*
 * struct cam_common_wr_bus_res_hw_info:
 *
 * @Brief:                 Resource information
 * @csl_res:               CSL port ID
 * @max_num_planes:        Maximum number of planes supported for resource
 * @wm_idx:                WM index array for planes
 */
struct cam_common_wr_bus_res_hw_info {
	uint32_t                                 csl_res;
	uint32_t                                 max_num_planes;
	uint32_t                                 wm_idx[CAM_PACKET_MAX_PLANES];
};

/*
 * struct cam_common_wr_constraint_error_info:
 *
 * @Brief:                 Structure for constraint error information
 * @bitmask:               Bitmask to identify the error
 * @error_description:     Description of the error
 */
struct cam_common_wr_constraint_error_info {
	uint32_t  bitmask;
	char     *error_description;
};

/*
 * struct cam_common_wr_bus_err_irq_desc:
 *
 * @Brief:                 Generic bus error irq description
 * @bitmask:               Error bit mask
 * @err_name:              Error short name
 * @desc:                  Error description
 */
struct cam_common_wr_bus_err_irq_desc {
	uint32_t  bitmask;
	char     *err_name;
	char     *desc;
};

/*
 * struct cam_common_wr_bus_core_hw_caps:
 *
 * @Brief:                   Structure holding the core caps
 * @valid_wm_client_mask:    Bit mask indicating valid write masters
 * @cap_mask:                Bus top level capability mask
 */
struct cam_common_wr_bus_core_hw_caps {
	uint64_t  valid_wm_client_mask;
	uint64_t  cap_mask;
};

/*
 * struct cam_common_wr_bus_shift_mask_info:
 *
 * @Brief:                                      Structure for shift and mask information
 * @comp_buf_done_shift:                        Shift for composite buffer done field
 * @comp_buf_done_mask:                         Mask for composite buffer done field
 * @image_size_violation_bit:                   Bit position for image size violation
 * @violation_bit:                              Bit position for violation
 * @cons_violation_bit:                         Bit position for constraint violation
 * @ubwc_microtile_channels_bit:                Bit position for UBWC microtile channels
 * @ubwc_max_bank_shift:                        Shift for UBWC max bank field
 * @ubwc_max_bank_mask:                         Mask for UBWC max bank field
 * @ubwc_lv3_bank_swiz_en_bit:                  Bit position for UBWC level 3 bank swizzle enable
 * @ubwc_lv2_bank_swiz_en_bit:                  Bit position for UBWC level 2 bank swizzle enable
 * @ubwc_lv1_bank_swiz_en_bit:                  Bit position for UBWC level 1 bank swizzle enable
 * @perf_counter_start_cmd_bit:                 Bit position for performance counter start command
 * @perf_counter_stop_cmd_bit:                  Bit position for performance counter stop command
 * @perf_counter_continous_mode_bit:            Bit position for performance counter continuous mode
 * @perf_counter_event_sel_shift:               Shift for performance counter event select field
 * @perf_counter_event_sel_mask:                Mask for performance counter event select field
 * @perf_counter_client_sel_shift:              Shift for performance counter client select field
 * @perf_counter_client_sel_mask:               Mask for performance counter client select field
 * @perf_counter_window_start_shift:            Shift for performance counter window start field
 * @perf_counter_window_start_mask:             Mask for performance counter window start field
 * @perf_counter_window_end_shift:              Shift for performance counter window end field
 * @perf_counter_window_end_mask:               Mask for performance counter window end field
 * @perf_counter_num_window_shift:              Shift for performance counter number of windows
 * @perf_counter_num_window_mask:               Mask for performance counter number of windows
 * @misr_en_bit_base:                           Base bit position for MISR enable
 * @misr3_sample_mode_bit_base:                 Base bit position for MISR3 sample mode
 * @misr_sel_shift:                             Shift for MISR select field
 * @misr_sel_mask:                              Mask for MISR select field
 * @misr_word_sel_shift:                        Shift for MISR word select field
 * @misr_word_sel_mask:                         Mask for MISR word select field
 * @qos_en_shift:                               Shift for QoS enable field
 * @qos_en_mask:                                Mask for QoS enable field
 * @qos_priority_shift:                         Shift for QoS priority field
 * @qos_priority_mask:                          Mask for QoS priority field
 * @ctxt_wr_sel_shift:                          Shift for context write select field
 * @ctxt_wr_sel_mask:                           Mask for context write select field
 * @ctxt_broadcase_bit:                         Bit position for context broadcast
 * @test_bus_en_bit:                            Bit position for test bus enable
 * @test_bus_source_sel_shift:                  Shift for test bus source select field
 * @test_bus_source_sel_mask:                   Mask for test bus source select field
 * @test_bus_internal_sel_shift:                Shift for test bus internal select field
 * @test_bus_internal_sel_mask:                 Mask for test bus internal select field
 * @client_en_bit:                              Bit position for client enable
 * @virtual_frame_en_bit:                       Bit position for virtual frame enable
 * @frame_header_en_bit:                        Bit position for frame header enable
 * @address_reuse_en_bit:                       Bit position for address reuse enable
 * @vfr_en_bit:                                 Bit position for VFR enable
 * @cons_chk_en_bit:                            Bit position for constraint check enable
 * @rcs_en_bit:                                 Bit position for RCS enable
 * @client_rate_ctrl_en_bit:                    Bit position for client rate control enable
 * @client_mode_shift:                          Shift for client mode field
 * @client_mode_mask:                           Mask for client mode field
 * @width_shift:                                Shift for width field
 * @width_mask:                                 Mask for width field
 * @height_shift:                               Shift for height field
 * @height_mask:                                Mask for height field
 * @format_shift:                               Shift for format field
 * @format_mask:                                Mask for format field
 * @alignment_bit:                              Bit position for alignment
 * @bw_limit_en_bit:                            Bit position for bandwidth limit enable
 * @bw_counter_limit_shift:                     Shift for bandwidth counter limit field
 * @bw_counter_limit_mask:                      Mask for bandwidth counter limit field
 * @ubwc_en_bit:                                Bit position for UBWC enable
 * @ubwc_compress_en_bit:                       Bit position for UBWC compression enable
 * @ubwc_format_shift:                          Shift for UBWC format field
 * @ubwc_format_mask:                           Mask for UBWC format field
 * @ubwc_bpp_indicator_shift:                   Shift for UBWC bits per pixel indicator field
 * @ubwc_bpp_indicator_mask:                    Mask for UBWC bits per pixel indicator field
 * @ubwc_format_desc_shift:                     Shift for UBWC format description field
 * @ubwc_format_desc_mask:                      Mask for UBWC format description field
 * @ubwc_gen_stats_bit:                         Bit position for UBWC generate statistics
 * @ubwc_stats_rst_bit:                         Bit position for UBWC statistics reset
 * @ubwc_ver_shift:                             Shift for UBWC version field
 * @ubwc_ver_mask:                              Mask for UBWC version field
 * @ubwc_lossy_mode_bit:                        Bit position for UBWC lossy mode
 * @ubwc_min_delta_dark0_shift:                 Shift for UBWC minimum delta dark 0 field
 * @ubwc_min_delta_dark0_mask:                  Mask for UBWC minimum delta dark 0 field
 * @ubwc_min_delta_dark1_shift:                 Shift for UBWC minimum delta dark 1 field
 * @ubwc_min_delta_dark1_mask:                  Mask for UBWC minimum delta dark 1 field
 * @ubwc_min_delta_dark2_shift:                 Shift for UBWC minimum delta dark 2 field
 * @ubwc_min_delta_dark2_mask:                  Mask for UBWC minimum delta dark 2 field
 * @ubwc_min_delta_bright0_shift:               Shift for UBWC minimum delta bright 0 field
 * @ubwc_min_delta_bright0_mask:                Mask for UBWC minimum delta bright 0 field
 * @ubwc_min_delta_bright1_shift:               Shift for UBWC minimum delta bright 1 field
 * @ubwc_min_delta_bright1_mask:                Mask for UBWC minimum delta bright 1 field
 * @ubwc_min_delta_bright2_shift:               Shift for UBWC minimum delta bright 2 field
 * @ubwc_min_delta_bright2_mask:                Mask for UBWC minimum delta bright 2 field
 * @ubwc_count_thresh_min_shift:                Shift for UBWC count threshold minimum field
 * @ubwc_count_thresh_min_mask:                 Mask for UBWC count threshold minimum field
 * @ubwc_lossy_init_val_shift:                  Shift for UBWC lossy initial value field
 * @ubwc_lossy_init_val_mask:                   Mask for UBWC lossy initial value field
 * @ubwc_pix_sum_depth_shift:                   Shift for UBWC pixel sum depth field
 * @ubwc_pix_sum_depth_mask:                    Mask for UBWC pixel sum depth field
 * @ubwc_offset_table_var_option_id_shift:      Shift for UBWC offset table variance option ID
 * @ubwc_offset_table_var_option_id_mask:       Mask for UBWC offset table variance option ID
 * @ubwc_offset_table_var_th_luma_shift:        Shift for UBWC offset table variance threshold luma
 * @ubwc_offset_table_var_th_luma_mask:         Mask for UBWC offset table variance threshold luma
 * @ubwc_offset_table_var_th_chroma_shift:      Shift for UBWC offset variance threshold chroma
 * @ubwc_offset_table_var_th_chroma_mask:       Mask for UBWC offset table variance threshold chroma
 * @syscache_alloc_shift:                       Shift for system cache allocation field
 * @syscache_alloc_mask:                        Mask for system cache allocation field
 * @syscache_trtype_shift:                      Shift for system cache transaction type field
 * @syscache_trtype_mask:                       Mask for system cache transaction type field
 * @syscache_index_shift:                       Shift for system cache index field
 * @syscache_index_mask:                        Mask for system cache index field
 * @syscache_min_foot_print_bit:                Bit position for system cache minimum footprint
 * @debug_status_0_sel_shift:                   Shift for debug status 0 select field
 * @debug_status_0_sel_mask:                    Mask for debug status 0 select field
 * @debug_status_1_sel_shift:                   Shift for debug status 1 select field
 * @debug_status_1_sel_mask:                    Mask for debug status 1 select field
 * @image_address_fifo_wrd_cnt_shift:           Shift for image address FIFO word count field
 * @image_address_fifo_wrd_cnt_mask:            Mask for image address FIFO word count field
 * @ubwc_address_fifo_wrd_cnt_shift:            Shift for UBWC address FIFO word count field
 * @ubwc_address_fifo_wrd_cnt_mask:             Mask for UBWC address FIFO word count field
 * @fh_address_fifo_wrd_cnt_shift:              Shift for frame header address FIFO word count field
 * @fh_address_fifo_wrd_cnt_mask:               Mask for frame header address FIFO word count field
 * @mc_read_sel_shift:                          Shift for multi-context read select field
 * @mc_write_sel_shift:                         Shift for multi-context write select field
 * @mc_ctxt_mask:                               Mask for multi-context field
 * @hw_ctxt_shift:                              Shift to extract HW context from context_pass_id
 */
struct cam_common_wr_bus_shift_mask_info {
	uint32_t comp_buf_done_shift;
	uint32_t comp_buf_done_mask;
	uint32_t image_size_violation_bit;
	uint32_t violation_bit;
	uint32_t cons_violation_bit;
	uint32_t ubwc_microtile_channels_bit;
	uint32_t ubwc_max_bank_shift;
	uint32_t ubwc_max_bank_mask;
	uint32_t ubwc_lv3_bank_swiz_en_bit;
	uint32_t ubwc_lv2_bank_swiz_en_bit;
	uint32_t ubwc_lv1_bank_swiz_en_bit;
	uint32_t perf_counter_start_cmd_bit;
	uint32_t perf_counter_stop_cmd_bit;
	uint32_t perf_counter_continous_mode_bit;
	uint32_t perf_counter_event_sel_shift;
	uint32_t perf_counter_event_sel_mask;
	uint32_t perf_counter_client_sel_shift;
	uint32_t perf_counter_client_sel_mask;
	uint32_t perf_counter_window_start_shift;
	uint32_t perf_counter_window_start_mask;
	uint32_t perf_counter_window_end_shift;
	uint32_t perf_counter_window_end_mask;
	uint32_t perf_counter_num_window_shift;
	uint32_t perf_counter_num_window_mask;
	uint32_t misr_en_bit_base;
	uint32_t misr3_sample_mode_bit_base;
	uint32_t misr_sel_shift;
	uint32_t misr_sel_mask;
	uint32_t misr_word_sel_shift;
	uint32_t misr_word_sel_mask;
	uint32_t qos_en_shift;
	uint32_t qos_en_mask;
	uint32_t qos_priority_shift;
	uint32_t qos_priority_mask;
	uint32_t ctxt_wr_sel_shift;
	uint32_t ctxt_wr_sel_mask;
	uint32_t ctxt_broadcase_bit;
	uint32_t test_bus_en_bit;
	uint32_t test_bus_source_sel_shift;
	uint32_t test_bus_source_sel_mask;
	uint32_t test_bus_internal_sel_shift;
	uint32_t test_bus_internal_sel_mask;

	uint32_t client_en_bit;
	uint32_t virtual_frame_en_bit;
	uint32_t frame_header_en_bit;
	uint32_t address_reuse_en_bit;
	uint32_t vfr_en_bit;
	uint32_t cons_chk_en_bit;
	uint32_t rcs_en_bit;
	uint32_t client_rate_ctrl_en_bit;
	uint32_t client_mode_shift;
	uint32_t client_mode_mask;
	uint32_t width_shift;
	uint32_t width_mask;
	uint32_t height_shift;
	uint32_t height_mask;
	uint32_t format_shift;
	uint32_t format_mask;
	uint32_t alignment_bit;
	uint32_t bw_limit_en_bit;
	uint32_t bw_counter_limit_shift;
	uint32_t bw_counter_limit_mask;
	uint32_t ubwc_en_bit;
	uint32_t ubwc_compress_en_bit;
	uint32_t ubwc_format_shift;
	uint32_t ubwc_format_mask;
	uint32_t ubwc_bpp_indicator_shift;
	uint32_t ubwc_bpp_indicator_mask;
	uint32_t ubwc_format_desc_shift;
	uint32_t ubwc_format_desc_mask;
	uint32_t ubwc_gen_stats_bit;
	uint32_t ubwc_stats_rst_bit;
	uint32_t ubwc_ver_shift;
	uint32_t ubwc_ver_mask;
	uint32_t ubwc_lossy_mode_bit;
	uint32_t ubwc_min_delta_dark0_shift;
	uint32_t ubwc_min_delta_dark0_mask;
	uint32_t ubwc_min_delta_dark1_shift;
	uint32_t ubwc_min_delta_dark1_mask;
	uint32_t ubwc_min_delta_dark2_shift;
	uint32_t ubwc_min_delta_dark2_mask;
	uint32_t ubwc_min_delta_bright0_shift;
	uint32_t ubwc_min_delta_bright0_mask;
	uint32_t ubwc_min_delta_bright1_shift;
	uint32_t ubwc_min_delta_bright1_mask;
	uint32_t ubwc_min_delta_bright2_shift;
	uint32_t ubwc_min_delta_bright2_mask;
	uint32_t ubwc_count_thresh_min_shift;
	uint32_t ubwc_count_thresh_min_mask;
	uint32_t ubwc_lossy_init_val_shift;
	uint32_t ubwc_lossy_init_val_mask;
	uint32_t ubwc_pix_sum_depth_shift;
	uint32_t ubwc_pix_sum_depth_mask;
	uint32_t ubwc_offset_table_var_option_id_shift;
	uint32_t ubwc_offset_table_var_option_id_mask;
	uint32_t ubwc_offset_table_var_th_luma_shift;
	uint32_t ubwc_offset_table_var_th_luma_mask;
	uint32_t ubwc_offset_table_var_th_chroma_shift;
	uint32_t ubwc_offset_table_var_th_chroma_mask;
	uint32_t syscache_alloc_shift;
	uint32_t syscache_alloc_mask;
	uint32_t syscache_trtype_shift;
	uint32_t syscache_trtype_mask;
	uint32_t syscache_index_shift;
	uint32_t syscache_index_mask;
	uint32_t syscache_min_foot_print_bit;
	uint32_t debug_status_0_sel_shift;
	uint32_t debug_status_0_sel_mask;
	uint32_t debug_status_1_sel_shift;
	uint32_t debug_status_1_sel_mask;
	uint32_t image_address_fifo_wrd_cnt_shift;
	uint32_t image_address_fifo_wrd_cnt_mask;
	uint32_t ubwc_address_fifo_wrd_cnt_shift;
	uint32_t ubwc_address_fifo_wrd_cnt_mask;
	uint32_t fh_address_fifo_wrd_cnt_shift;
	uint32_t fh_address_fifo_wrd_cnt_mask;
	uint32_t mc_read_sel_shift;
	uint32_t mc_write_sel_shift;
	uint32_t mc_ctxt_mask;
	uint32_t hw_ctxt_shift;
};

/*
 * struct cam_common_wr_bus_hw_info:
 *
 * @Brief:                 HW register info for entire Bus
 * @common_reg:            Register offsets for common registers
 * @bus_client_reg:        Register offsets for client specific registers
 * @shift_mask_info:       Shift and mask information
 * @bus_err_desc:          Bus error irq descriptor table
 * @core_caps:             Bus top level capabilities
 * @client_caps:           Client specific HW capability
 * @cons_err:              Info of possible constraint errors
 * @log_type:              Log type for driver ie: CAM_ISP, CAM_ICP
 * @comp_done_mask:        Composite buffer done mask table
 * @mc_comp_done_mask:     Multi-context composite buffer done mask table
 * @irq_mask:              Default values of irq mask
 * @ubwc_static_ctrl:      UBWC static config
 * @ubwc_format_supported: Bitmask of UBWC formats supported by this platform
 * @ubwc_ver_supported:    Bitmask of UBWC versions supported by this platform
 * @bpp_indicator_val:     Per-platform HW register values for UBWC BPP indicator
 * @lossy_mode_val:        Per-platform HW register values for UBWC lossy mode
 * @ubwc_cfa_format_val:   Per-platform HW register values for UBWC CFA format
 * @version:               Version of structure
 * @wr_bus_base:           Offset of bus in core
 * @client_reg_base:       Client register base
 * @client_reg_size:       Size of client specific register space
 * @num_cons_err:          Number of possible constraint errors
 * @out_res_base:          Base out resource
 * @num_bus_errors:        Number of bus error irq descriptors
 * @num_comp_grp:          Number of composite groups supported
 * @query_sel_val:         Value to write into DMI selector register to trigger HW query
 * @max_supported_passes:  Max supported passes for this write engine
 * @is_res_sharing:        Flag to indicate if resource sharing is enabled
 * @hw_type:               Core HW name
 * @is_hw_query_supported: Flag to indicate if HW query is supported
 */
struct cam_common_wr_bus_hw_info {
	struct cam_common_wr_bus_reg_offset_common     *common_reg;
	struct cam_common_wr_bus_reg_offset_bus_client *bus_client_reg;
	struct cam_common_wr_bus_shift_mask_info       *shift_mask_info;
	struct cam_common_wr_bus_err_irq_desc          *bus_err_desc;
	struct cam_common_wr_bus_core_hw_caps           core_caps;
	struct cam_common_wr_bus_client_hw_caps        *client_caps;
	struct cam_common_wr_constraint_error_info      cons_err[CAM_COMMMON_WR_BUS_CONS_ERR_MAX];
	uint64_t                                        log_type;
	uint32_t                                        comp_done_mask[
								CAM_COMMON_WR_BUS_COMP_GRP_MAX];
	uint32_t                                        mc_comp_done_mask[
								CAM_COMMON_WR_BUS_COMP_GRP_MAX];
	uint32_t                                        irq_mask[CAM_COMMON_WR_BUS_MAX_IRQ_REG];
	uint32_t                                        ubwc_static_ctrl;
	union cam_bus_wr_ubwc_format                    ubwc_format_supported;
	union cam_bus_wr_ubwc_ver                       ubwc_ver_supported;
	uint32_t                                        bpp_indicator_val[
								CAM_COMMON_WR_BUS_UBWC_BPP_NUM];
	uint32_t                                        lossy_mode_val[
							CAM_COMMON_WR_BUS_UBWC_LOSSY_MODE_NUM];
	uint32_t                                        ubwc_cfa_format_val[
							CAM_COMMON_WR_BUS_UBWC_CFA_FORMAT_NUM];
	uint32_t                                        version;
	uint32_t                                        wr_bus_base;
	uint32_t                                        client_reg_base;
	uint32_t                                        client_reg_size;
	uint32_t                                        num_cons_err;
	uint32_t                                        out_res_base;
	uint32_t                                        num_bus_errors;
	uint32_t                                        num_comp_grp;
	uint32_t                                        query_sel_val;
	uint32_t                                        max_supported_passes;
	uint32_t                                        is_res_sharing;
	char                                            hw_type[25];
	bool                                            is_hw_query_supported;
};

/*
 * struct cam_common_wr_bus_acquire:
 *
 * @Brief:                 Structure to acquire resource
 * @csl_res:               Resource ID to be acquired
 * @hw_context_id:         HW context id to be acquired
 * @format:                Format of the acquired resource
 */
struct cam_common_wr_bus_acquire {
	uint32_t                   csl_res;
	uint32_t                   hw_context_id;
	uint32_t                   format;
};

/*
 * struct com_common_wr_bus_pass_info:
 *
 * @Brief:                 Structure holding per pass resources information
 * @num_res:               Number of resources
 * @num_stripes:           Number of stripes/passes fetched from plane
 * @csl_res:               CSL resource IDs valid for pass
 */
struct com_common_wr_bus_pass_info {
	uint32_t num_res;
	uint32_t num_stripes;
	uint32_t csl_res[CAM_COMMON_BUS_OUT_MAX];
};

/*
 * struct cam_common_wr_bus_config:
 *
 * @Brief:                 Input to pass the bus configuration for a request
 * @config_blob:           Blob for the input parameters
 * @num_passes:            Config provided for num_passes                            --Output
 * @pass_res_info:         Per pass info retrieved from the config for each resource --Output
 */
struct cam_common_wr_bus_config {
	struct cam_common_bus_wr_blob_config *config_blob;
	uint32_t                                num_passes;
	struct com_common_wr_bus_pass_info      pass_res_info[CAM_COMMON_WR_BUS_MAX_PASSES];
};

/*
 * struct cam_common_wr_plane_io_cfg:
 *
 * @Brief:                 Address information for a client
 * @image_addr:            Image IOVA address
 * @ubwc_meta_addr:        UBWC meta IOVA address
 * @frame_header_addr:     Frame header IOVA address
 * @valid_addr_mask:       Mask to indicate which addresses are valid
 * @slice_height:          Slice height for line-based programming
 * @plane_stride:          Plane stride value for line-based programming
 * @ubwc_meta_size:        UBWC metadata buffer size
 */
struct cam_common_wr_plane_io_cfg {
	dma_addr_t     image_addr;
	dma_addr_t     ubwc_meta_addr;
	dma_addr_t     frame_header_addr;
	uint32_t       valid_addr_mask;
	uint32_t       slice_height;
	uint32_t       plane_stride;
	uint32_t       ubwc_meta_size;
};

/*
 * struct cam_common_wr_bus_bl_update:
 *
 * @Brief:                 Structure to get buffer list update
 * @plane_io:              Per plane IOVA addresses
 * @cpu_addr:              Base CPU address to start writing the cmds
 * @cdm_ops:               CDM operations
 * @dump_addr:             Pointer to the dump buffer cpu address
 * @remaining_dump_size:   Remaining dump buf size
 * @csl_res:               Resource ID
 * @num_planes:            Number of valid planes
 * @hw_ctxt_id_mask:       HW context ID mask (BIT(n) for context n)
 * @is_stripe_based:       Flag to indicate if core is stripe based
 * @pass_idx:              Pass index for which BL are required if is_pass_based is set
 * @stripe_idx:            Stripe index for which BL is required if is_stripe_based is set
 * @batch_idx:             Batch index for which BL are required
 * @remaining_size:        Remaining size of the cmd buffer
 * @size:                  Size of BL                               --Output
 */
struct cam_common_wr_bus_bl_update {
	struct cam_common_wr_plane_io_cfg     plane_io[CAM_PACKET_MAX_PLANES];
	uint32_t                             *cpu_addr;
	struct cam_cdm_utils_ops             *cdm_ops;
	uint32_t                            **dump_addr;
	size_t                               *remaining_dump_size;
	uint32_t                              csl_res;
	uint32_t                              num_planes;
	uint32_t                              hw_ctxt_id_mask;
	uint32_t                              is_stripe_based;
	uint32_t                              pass_idx;
	uint32_t                              stripe_idx;
	uint32_t                              batch_idx;
	uint32_t                              remaining_size;
	uint32_t                              size;
};

/*
 * struct cam_common_wr_client_debug:
 *
 * @Brief:                 Structure for client debug values
 * @valid_debug_val:       Count of valid debug values              --Output
 * @debug_val:             Array containing debug values            --Output
 */
struct cam_common_wr_client_debug {
	uint32_t valid_debug_val;
	int debug_val[CAM_COMMON_WR_BUS_DEBUG_MAX];
};

/*
 * struct cam_common_out_debug:
 *
 * @Brief:                 Structure for out resource debug values
 * @csl_res:               CSL resource ID
 * @num_plane:             Number of planes                         --Output
 * @client_debug:          Array of client specific debug values    --Output
 */
struct cam_common_out_debug {
	uint32_t   csl_res;
	uint32_t   num_plane;
	struct cam_common_wr_client_debug client_debug[CAM_PACKET_MAX_PLANES];
};

/*
 * struct cam_common_wr_bus_debug_reg_val:
 *
 * @Brief:                 Structure for debug register values
 * @dump_val_mask:         Bitmask for debug values to be fetched
 * @csl_res:               Resource ID for which debug values are needed
 * @hw_context_id:         HW context ID
 * @last_consumed_address: Last consumed address for each plane     --Output
 * @num_perf_count:        Number of performance counters fetched   --Output
 * @perf_counter_val:      Values of performance counters           --Output
 * @res_debug:             Resource level debug values              --Output
 */
struct cam_common_wr_bus_debug_reg_val {
	uint32_t dump_val_mask;
	uint32_t csl_res;
	uint32_t hw_context_id;
	uint32_t last_consumed_address[CAM_PACKET_MAX_PLANES];
	uint32_t num_perf_count;
	uint32_t perf_counter_val[CAM_COMMON_MAX_PERF_COUNTER];
	struct cam_common_out_debug res_debug;
};

/*
 * struct cam_common_wr_bus_dis_cmd:
 *
 * @Brief:                 Structure to disable all wms
 * @cpu_addr:              Base CPU address to start writing the cmds
 * @remaining_size:        Remaining size of the cmd buffer
 * @cdm_ops:               CDM operations
 * @dump_addr:             Pointer to the dump buffer cpu address
 * @remaining_dump_size:   Remaining dump buf size
 * @size:                  Size of BL                               --Output
 */
struct cam_common_wr_bus_dis_cmd {
	uint32_t                             *cpu_addr;
	uint32_t                              remaining_size;
	struct cam_cdm_utils_ops             *cdm_ops;
	uint32_t                            **dump_addr;
	size_t                               *remaining_dump_size;
	uint32_t                              size;
};

/*
 * struct cam_common_wr_bus_init_cmd:
 *
 * @Brief:                 Per-packet init cfg priming. Caller invokes once
 *                         per packet (before any BL_UPDATE).
 * @cpu_addr:              Base CPU address to start writing the cmds
 * @cdm_ops:               CDM operations
 * @dump_addr:             Pointer to the dump buffer cpu address
 * @remaining_dump_size:   Remaining dump buf size
 * @remaining_size:        Remaining size of the cmd buffer
 * @size:                  Size of BL                               --Output
 */
struct cam_common_wr_bus_init_cmd {
	uint32_t                             *cpu_addr;
	struct cam_cdm_utils_ops             *cdm_ops;
	uint32_t                            **dump_addr;
	size_t                               *remaining_dump_size;
	uint32_t                              remaining_size;
	uint32_t                              size;
};

/*
 * enum cam_common_wr_bus_emit_type:
 *
 * @Brief:                 Selects which CDM cmd is emitted by
 *                         cam_common_wr_bus_emit_cmd. All variants emit
 *                         into the caller-provided buffer; only the inputs
 *                         differ per type.
 * @CAM_COMMON_WR_BUS_EMIT_INIT_CFG:       Per-packet ctxt_cfg priming.
 *                                         Caller invokes once per packet
 *                                         before any BL_UPDATE.
 * @CAM_COMMON_WR_BUS_EMIT_BL_UPDATE:      Per-frame BL (consumes
 *                                         UMD-stashed per-pass config); for
 *                                         MC, the bus self-emits ctxt_sel
 *                                         based on bl_update->hw_ctxt_id_mask.
 * @CAM_COMMON_WR_BUS_EMIT_DISABLE_ALL_WM: KMD disable-all
 */
enum cam_common_wr_bus_emit_type {
	CAM_COMMON_WR_BUS_EMIT_INIT_CFG,
	CAM_COMMON_WR_BUS_EMIT_BL_UPDATE,
	CAM_COMMON_WR_BUS_EMIT_DISABLE_ALL_WM,
};

/*
 * struct cam_common_wr_bus_emit_cmd:
 *
 * @Brief:                 Unified CDM-cmd emission descriptor; @type
 *                         selects the variant and the matching pointer in
 *                         @u must be non-NULL and outlive the call.
 * @type:                  Emission variant (see cam_common_wr_bus_emit_type)
 * @u.init_cfg:            Input for CAM_COMMON_WR_BUS_EMIT_INIT_CFG
 * @u.bl_update:           Input for CAM_COMMON_WR_BUS_EMIT_BL_UPDATE
 * @u.disable_cmd:         Input for CAM_COMMON_WR_BUS_EMIT_DISABLE_ALL_WM
 */
struct cam_common_wr_bus_emit_cmd {
	enum cam_common_wr_bus_emit_type           type;
	union {
		struct cam_common_wr_bus_init_cmd          *init_cfg;
		struct cam_common_wr_bus_bl_update         *bl_update;
		struct cam_common_wr_bus_dis_cmd           *disable_cmd;
	} u;
};

/*
 * struct cam_common_wr_bus:
 *
 * @Brief:                  Main structure for the write bus
 * @hw_info:                Hardware information
 * @top_half_handler:       Top half IRQ handler for this instance
 * @bottom_half_handler:    Bottom half IRQ handler for this instance
 * @hw_base:                MMIO register base for this HW instance
 * @resource_acquired_mask: Mask of acquired resources
 * @ctx_list:               List of contexts
 * @th_payload:             Top half payload array
 * @payload_list:           List of payloads
 * @payload_lock:           Lock for payload list
 * @client_base:            Array storing client address base for each client
 * @hw_idx:                 Index of this HW instance
 */
struct cam_common_wr_bus {
	struct cam_common_wr_bus_hw_info       *hw_info;
	CAM_COMMON_WR_BUS_TOP_HALF             top_half_handler;
	CAM_COMMON_WR_BUS_BOTTOM_HALF         bottom_half_handler;
	void __iomem                          *hw_base;
	uint64_t                               resource_acquired_mask;
	struct list_head                       ctx_list;
	struct cam_common_wr_bus_th_payload    th_payload[CAM_COMMON_WR_BUS_PAYLOAD_MAX];
	struct list_head                       payload_list;
	spinlock_t                             payload_lock;
	uint64_t                               client_base[CAM_COMMON_BUS_OUT_MAX];
	uint32_t                               hw_idx;
};

/**
 * cam_common_wr_bus_init()
 * @brief: This function will register the client for a HW and create a handle for bus config
 *         during init time, and return it.
 * @bus_info: structure storing all the information related to bus_hw
 * @hw_base:  MMIO register base address for this HW instance
 * @hw_idx:   Index of this HW instance
 */
uint32_t *cam_common_wr_bus_init(struct cam_common_wr_bus_hw_info *bus_info,
	void __iomem *hw_base, uint32_t hw_idx);

/**
 * cam_common_wr_bus_get_handlers()
 * @brief: Returns the top and bottom half IRQ handlers for a bus instance.
 * @bus_hdl:     Handle returned by cam_common_wr_bus_init()
 * @top_half:    Output — top half handler function pointer
 * @bottom_half: Output — bottom half handler function pointer
 */
int cam_common_wr_bus_get_handlers(uint32_t *bus_hdl,
	CAM_COMMON_WR_BUS_TOP_HALF *top_half,
	CAM_COMMON_WR_BUS_BOTTOM_HALF *bottom_half);

/**
 * cam_common_wr_bus_top_acquire()
 * @brief: This function will acquire a context for bus
 * @bus_hdl:      Handle of bus
 * @ctx_id:       Context id of ctx
 */
uint32_t *cam_common_wr_bus_top_acquire(uint32_t *bus_hdl,
		uint32_t ctx_id);

/**
 * cam_common_bus_acquire()
 * @brief: This function will acquire the resource of bus. The major functionality of this function
 *         will be to avoid multiple acquires in per-port scenarios and configuring context mask
 *         for resource
 * @bus_ctx_hdl:  Handle of bus context
 * @acquire_info: structure storing all the information related to acquire
 */
uint32_t cam_common_wr_bus_acquire(uint32_t *bus_ctx_hdl,
		struct cam_common_wr_bus_acquire *acquire_info);


/**
 * cam_common_bus_get_caps()
 * @brief: For HW query enable HWs, this function will update the hw_info structure and return it.
 *         For, non-query HWs, it will just return the earlier passed structure
 * @bus_hdl:      Handle of bus
 */
struct cam_common_wr_bus_hw_info *cam_common_wr_bus_get_caps(uint32_t *bus_hdl);

/**
 * cam_common_wr_bus_config_update()
 * @brief: Update the internal structure according to the bus config update
 * @bus_ctx_hdl:  Handle of bus context
 * @write_cmd: structure storing all the valid values to be updated in registers
 */
int cam_common_wr_bus_config_update(uint32_t *bus_ctx_hdl, struct cam_common_wr_bus_config *update);

/**
 * cam_common_wr_bus_emit_cmd()
 * @brief:        Emit a CDM command for the write bus; the variant is
 *                selected by @cmd->type and the matching pointer in @cmd->u
 *                must be non-NULL.
 * @bus_ctx_hdl:  Handle of bus context
 * @cmd:          Unified emission descriptor (see cam_common_wr_bus_emit_cmd)
 */
int cam_common_wr_bus_emit_cmd(uint32_t *bus_ctx_hdl,
	struct cam_common_wr_bus_emit_cmd *cmd);

/**
 * cam_common_bus_cfg_perf()
 * @brief: Update the perf counter cfg
 * @bus_ctx_hdl:  Handle of bus context
 * @perf_cfg: cfg to be updated in all perf counter
 */
int cam_common_wr_bus_cfg_perf(int32_t *bus_ctx_hdl, uint32_t perf_cnt_idx, uint32_t perf_cfg);

/**
 * cam_common_bus_get_debug_registers()
 * @brief: Fetch the values of debug registers
 * @bus_ctx_hdl:  Handle of bus context
 * @perf_cntr_val: cfg to get debug registers
 */
int cam_common_wr_bus_get_debug_reg(int32_t *bus_ctx_hdl,
		struct cam_common_wr_bus_debug_reg_val *debug_val);

/**
 * cam_common_bus_release()
 * @brief: This function will clear the bookkeeping done for csl resource
 * @bus_ctx_hdl:  Handle of bus context
 * @csl_res: resource id
 */
int cam_common_wr_bus_release(uint32_t *bus_ctx_hdl, uint32_t csl_res);

/**
 * cam_common_wr_bus_top_release()
 * @brief: This function will release a context for bus
 * @bus_ctx_hdl:  Handle of bus context
 */
int cam_common_wr_bus_top_release(uint32_t *bus_ctx_hdl);

/**
 * cam_common_wr_bus_deinit()
 * @brief: This function will clear the bus_hdl
 * @bus_hdl: Handle for bus
 */
int cam_common_wr_bus_deinit(uint32_t *bus_hdl);

/**
 * cam_common_bus_wr_init_hw()
 * @brief: This function initializes the write bus hardware
 * @bus_hdl: Handle for bus
 */
int cam_common_bus_wr_init_hw(uint32_t *bus_hdl);

/**
 * cam_common_bus_wr_deinit_hw()
 * @brief: This function deinitializes the write bus hardware
 * @bus_hdl: Handle for bus
 */
int cam_common_bus_wr_deinit_hw(uint32_t *bus_hdl);

/**
 * cam_common_bus_wr_get_mode()
 * @brief: Translates a common bus write mode to the VFE WM mode enum value
 * @mode: Common bus write mode (CAM_COMMON_BUS_WR_MODE_*)
 * @log_type: Log type to use for warnings
 */
int cam_common_bus_wr_get_mode(uint32_t mode, uint64_t log_type);

/**
 * cam_common_bus_wr_get_ubwc_cfa_format_val()
 * @brief:                Translates a cam_ubwc_cfa_format value to the platform-specific
 *                        HW register value. Callers pass the per-platform values directly;
 *                        unsupported formats and NULL array default to
 *                        CAM_UBWC_CFA_FORMAT_1x1 with a warning or error.
 * @fmt:                  CFA format from userspace, see CAM_UBWC_CFA_FORMAT_* macros
 * @ubwc_cfa_format_val:  HW register values array, one entry per CAM_UBWC_CFA_FORMAT_*
 * @num_entries:          Number of entries in @ubwc_cfa_format_val (use ARRAY_SIZE)
 * @log_type:             Log type to use for warnings/errors
 */
uint32_t cam_common_bus_wr_get_ubwc_cfa_format_val(
	uint32_t fmt,
	uint32_t *ubwc_cfa_format_val,
	uint32_t num_entries,
	uint64_t log_type);

/**
 * cam_common_bus_wr_get_ubwc_bpp_indicator_val()
 * @brief:               Translates a cam_ubwc_bpp value to the platform-specific
 *                       HW register value. Unsupported values and NULL array
 *                       default to CAM_UBWC_BPP_10 with a warning or error.
 * @bpp:                 BPP indicator from userspace, see CAM_UBWC_BPP_* macros
 * @bpp_indicator_val:   Per-platform HW register values indexed by CAM_UBWC_BPP_* macros
 * @num_entries:         Number of entries in @bpp_indicator_val (use ARRAY_SIZE)
 * @log_type:            Log type to use for warnings/errors
 */
uint32_t cam_common_bus_wr_get_ubwc_bpp_indicator_val(
	uint32_t bpp,
	uint32_t *bpp_indicator_val,
	uint32_t num_entries,
	uint64_t log_type);

/**
 * cam_common_bus_wr_get_ubwc_lossy_mode_val()
 * @brief:           Translates a cam_ubwc_lossy_mode value to the platform-specific
 *                   HW register value. Unsupported values default to
 *                   CAM_UBWC_LOSSY_MODE_LOSSLESS with a warning.
 * @lossy_mode:      Lossy mode from userspace, see CAM_UBWC_LOSSY_MODE_* macros
 * @lossy_mode_val:  Per-platform HW register values indexed by CAM_UBWC_LOSSY_MODE_* macros
 * @num_entries:     Number of entries in @lossy_mode_val (use ARRAY_SIZE)
 * @log_type:        Log type to use for warnings
 */
uint32_t cam_common_bus_wr_get_ubwc_lossy_mode_val(
	uint32_t lossy_mode,
	uint32_t *lossy_mode_val,
	uint32_t num_entries,
	uint64_t log_type);

/*
 * cam_common_bus_wr_ubwc_ver - UAPI CAM_UBWC_VER_* to UBWC_CTRL_2[3:0] HW
 * register value mapping. Common across all platforms per HW spec.
 * Index = CAM_UBWC_VER_* value; entry = HW register encoding.
 */
static const uint32_t cam_common_bus_wr_ubwc_ver[] = {
	[CAM_UBWC_VER_3_0] = 1,
	[CAM_UBWC_VER_4_0] = 2,
	[CAM_UBWC_VER_4_4] = 3,
	[CAM_UBWC_VER_5_0] = 4,
	[CAM_UBWC_VER_6_0] = 5,
	[CAM_UBWC_VER_7_0] = 6,
	[CAM_UBWC_VER_7_1] = 7,
};

/*
 * cam_common_bus_wr_ubwc_format - UAPI CAM_UBWC_FORMAT_* to
 * UBWC_MODE_CFG[7:4] HW register value mapping. Common across all
 * platforms per HW spec.
 * Index = CAM_UBWC_FORMAT_* value; entry = HW register encoding.
 */
static const uint32_t cam_common_bus_wr_ubwc_format[] = {
	[CAM_UBWC_FORMAT_NV12_Y]     = 0,
	[CAM_UBWC_FORMAT_NV12_UV]    = 1,
	[CAM_UBWC_FORMAT_TP10_Y]     = 2,
	[CAM_UBWC_FORMAT_TP10_UV]    = 3,
	[CAM_UBWC_FORMAT_NV12_4R_Y]  = 4,
	[CAM_UBWC_FORMAT_NV12_4R_UV] = 5,
	[CAM_UBWC_FORMAT_P010_Y]     = 6,
	[CAM_UBWC_FORMAT_P010_UV]    = 7,
	[CAM_UBWC_FORMAT_P016_Y]     = 8,
	[CAM_UBWC_FORMAT_P016_UV]    = 9,
	[CAM_UBWC_FORMAT_BAYER_TP10] = 10,
	[CAM_UBWC_FORMAT_P012_Y]     = 11,
	[CAM_UBWC_FORMAT_P012_UV]    = 12,
	[CAM_UBWC_FORMAT_G016_Y]     = 13,
	[CAM_UBWC_FORMAT_G016_UV]    = 14,
	[CAM_UBWC_FORMAT_BAYER16]    = 15,
};

/**
 * cam_common_bus_wr_get_ubwc_ver_val()
 * @brief:          Translates a cam_ubwc_ver value to the platform-specific
 *                  UBWC_CTRL_2[3:0] hardware register value. Validates against
 *                  both the array bounds and the platform-supported bitmask;
 *                  unsupported or NULL array defaults to CAM_UBWC_VER_3_0
 *                  with a warning or error.
 * @ver:            UBWC version from userspace, see CAM_UBWC_VER_* macros
 * @ubwc_ver_val:   Per-platform HW register values indexed by CAM_UBWC_VER_*
 * @num_entries:    Number of entries in @ubwc_ver_val (use ARRAY_SIZE)
 * @ver_supported:  Platform supported versions bitmask,
 *                  see union cam_bus_wr_ubwc_ver
 * @log_type:       Log type to use for warnings/errors
 */
uint32_t cam_common_bus_wr_get_ubwc_ver_val(
	uint32_t ver,
	const uint32_t *ubwc_ver_val,
	uint32_t num_entries,
	union cam_bus_wr_ubwc_ver ver_supported,
	uint64_t log_type);

/**
 * cam_common_bus_wr_get_ubwc_format_val()
 * @brief:                    Translates a cam_ubwc_format value to the
 *                            platform-specific HW register value using
 *                            cam_common_bus_wr_ubwc_format[]. Validates
 *                            against both array bounds and the platform
 *                            supported bitmask; unsupported or NULL array
 *                            defaults to CAM_UBWC_FORMAT_NV12_Y with a
 *                            warning or error.
 * @fmt:                      UBWC format from userspace, see CAM_UBWC_FORMAT_* macros
 * @ubwc_format_val:          HW register values array, indexed by CAM_UBWC_FORMAT_*
 * @num_entries:              Number of entries in @ubwc_format_val (use ARRAY_SIZE)
 * @ubwc_format_supported:    Platform supported formats mask,
 *                            see union cam_bus_wr_ubwc_format
 * @log_type:                 Log type to use for warnings/errors
 */
uint32_t cam_common_bus_wr_get_ubwc_format_val(
	uint32_t fmt,
	const uint32_t *ubwc_format_val,
	uint32_t num_entries,
	union cam_bus_wr_ubwc_format ubwc_format_supported,
	uint64_t log_type);

/**
 * cam_common_wr_bus_get_res_for_mid()
 * @brief:      Look up which CSL resource owns a given MID
 * @hw_info:    Pointer to the bus WR hw_info descriptor
 * @mid:        MID value to search for
 * @out_res_id: Output — the CSL resource ID that owns this MID
 *
 * Return: 0 on success, -ENOENT if no resource owns the given MID
 */
int cam_common_wr_bus_get_res_for_mid(
	struct cam_common_wr_bus_hw_info *hw_info,
	uint32_t mid, uint32_t *out_res_id);

#endif /* _CAM_COMMON_WR_BUS_H_ */

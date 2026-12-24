/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __UAPI_CAM_POSTPROCESSOR_DEFS_H__
#define __UAPI_CAM_POSTPROCESSOR_DEFS_H__

#include <media/cam_defs.h>
#include <media/cam_cpas.h>

/*
 * PP shortened for post processor
 */

/* Stream name char limit */
#define CAM_PP_STREAM_NAME_SIZE  256

/* Definitions for HW Types */
#define CAM_PP_UNKNOWN_DEV_TYPE  0
#define CAM_PP_CUSTOM_DEV_TYPE   1
#define CAM_PP_MAX_HW_DEV_TYPES  8

/* Definitions for Stream Types */
#define CAM_PP_STREAM_TYPE_RT    1
#define CAM_PP_STREAM_TYPE_SRT   2
#define CAM_PP_STREAM_TYPE_NRT   3

/*
 *  31    28                        0
 *  +------+------------------------+
 *  | pass |       resource         |
 *  +------+------------------------+
 *
 *  Specify pass index in MSB[28:31]
 *  Bits [0:27] will define the resource input/output port
 *  Use the resource when acquiring, submit with corresponding pass index
 *  if relevant in the IO config
 *
 *  Note: A pass_idx value of N should be specified as N-1
 */

#define CAM_PP_PASS_IDX_BIT_MASK 0xf0000000

/* Packet opcode - one type */
#define CAM_PP_PKT_OPCODE_CONFIG     0x1

/* Command buffer meta types */
#define CAM_PP_PKT_META_CONFIG_TYPE  0x1
#define CAM_PP_PKT_META_BLOB_TYPE    0x2

/* Max batch size supported currently */
#define CAM_PP_MAX_BATCH_SIZE        0x20

/* Max number of cmd buffers supported */
#define CAM_PP_MAX_CMD_BUFS          0x40

/* Max number of passes supported */
#define CAM_PP_MAX_PASSES            0x10

/* Query blob types */
#define CAM_PP_GENERIC_QUERY_BLOB_BASE   CAM_COMMON_QUERY_BLOB_END
#define CAM_PP_GENERIC_QUERY_BLOB        (CAM_PP_GENERIC_QUERY_BLOB_BASE + 0x1)

/* PP blob Types - custom can define before the base */
#define CAM_PP_GENERIC_BLOB_TYPE_BASE            0x40
#define CAM_PP_GENERIC_BLOB_TYPE_CLK_BW_INFO     (CAM_PP_GENERIC_BLOB_TYPE_BASE + 1)
#define CAM_PP_GENERIC_BLOB_TYPE_MAX             (CAM_COMMON_GENERIC_BLOB_BASE - 1)

/* PP Command Buffer Scope */
#define CAM_PP_CMD_BUF_FOR_BATCH     0x1
#define CAM_PP_CMD_BUF_FOR_FRAME     0x2
#define CAM_PP_CMD_BUF_FOR_PASS      0x3
#define CAM_PP_CMD_BUF_FOR_STRIPE    0x4
#define CAM_PP_CMD_BUF_FOR_DUMP      0x5

/*
 * PP Command Buf Type
 * Broadly divided into single/double buffer config
 */
#define CAM_PP_CMD_BUF_SINGLE_BUFFERED 0x1
#define CAM_PP_CMD_BUF_DOUBLE_BUFFERED 0x2

/*
 * PP Command Config Type
 */
#define CAM_PP_CMD_BUF_DMI_CONFIG      0x1

/* Acquire feature flag indicators */
#define CAM_PP_ACQUIRE_STREAM_PASS_BASED      BIT(0)
#define CAM_PP_ACQUIRE_STREAM_STRIPE_BASED    BIT(1)

/* In/Out resource max - generic max */
#define CAM_PP_ACQ_RES_MAX              0xF

/**
 * struct cam_pp_clk_bw_update - Clock and Bandwidth update for a request
 *
 * @version:         Struct version
 * @budget_ns:       Time required to process the frame
 * @frame_cycles:    Frame cycles needed to process the frame
 * @rt_flag:         Flag to indicate real time stream
 * @num_paths:       Number of paths voted for
 * @axi_path:        Per path vote info for PP
 *
 */
struct cam_pp_clk_bw_update {
	__u32 version;
	__u64 budget_ns;
	__u32 frame_cycles;
	__u32 rt_flag;
	__u32 num_paths;
	struct cam_axi_per_path_bw_vote axi_path[];
};

/**
 * struct cam_pp_cmd_buf_info - cmd buf info
 *
 * @version                 : Struct version
 * @cmd_buf_scope           : Defines the scope of the cmd buffer if it
 *                            has to be applied to the frame, for a given pass,
 *                            stripe, or hangdump buffer
 * @cmd_buf_type            : Type defines if it is single/double buffer config
 * @cmd_config_type         : To indicate for DMI, or indirect cmd
 * @reuse                   : If set reuse config pertaining to the same scope & type
 *                            from previous request
 * @mem_handle              : Memory handle pertaining to the cmd buffer
 * @offset                  : Offset to use within the cmd buffer of the batch
 * @size                    : Size of the cmd buffer
 * @length_used             : Length of the cmd buffer that is already used
 * @pass_index              : Pass index for this cmd buf, zero indexed, 0 would indicate pass 0
 * @stripe_index            : Stripe index for this cmd buf, zero indexed, 0 would indicate stripe 0
 * @disable_prefetch        : If set, prefetch will be disabled in cdm after loading this cmd bl
 * @num_valid_params        : Number of valid params
 * @valid_param_mask        : Mask to indicate valid params
 * @params                  : Additional params if applicable
 *
 */
struct cam_pp_cmd_buf_info {
	__u32 version;
	__u32 cmd_buf_scope;
	__u32 cmd_buf_type;
	__u32 cmd_config_type;
	__u32 reuse;
	__s32 mem_handle;
	__u32 offset;
	__u32 size;
	__u32 length_used;
	__u32 pass_index;
	__u32 stripe_index;
	__u32 disable_prefetch;
	__u32 num_valid_params;
	__u32 valid_param_mask;
	__u32 params[6];
};

/**
 * struct cam_pp_config_meta - config meta cmd buffer
 *
 * @version              : Struct version
 * @reserved             : Reserved for alignment
 * @batch_size           : Batch size associated with this request
 * @reuse_config         : Reuse cmd buffer config from previous frame
 *                         for the given stream
 * @num_cmd_bufs         : Number of command buffers in each frame of the batch
 * @cmd_buf              : Command buffer info
 *
 * size in cam_cmd_buf_desc should be size of this structure and
 * totalling cmd buffer info structures per frame of the given batch
 */
struct cam_pp_config_meta {
	__u32 version;
	__u32 reserved;
	__u32 batch_size;
	__u32 reuse_config;
	__u32 num_cmd_bufs[CAM_PP_MAX_BATCH_SIZE];
	struct cam_pp_cmd_buf_info cmd_buf[][CAM_PP_MAX_CMD_BUFS];
};

/**
 * struct cam_pp_dev_hw_info - HW device info supported by the driver
 *
 * @hw_dev_type:        HW device type refer definitions above
 * @hw_version:         HW device version (major | minor | revision)
 * @num_instances:      Number of HW instances of this device type
 * @num_valid_params:   Number of valid params if applicable
 * @valid_param_mask:   Valid param mask
 * @valid_params:       Valid params if applicable
 *
 */
struct cam_pp_dev_hw_info {
	__u32 hw_dev_type;
	__u32 hw_version;
	__u32 num_instances;
	__u32 num_valid_params;
	__u32 valid_param_mask;
	__u32 valid_params[3];
};

/**
 * struct cam_pp_query_caps - Query caps supported only through
 *                            CAM_QUERY_CAP_GENERIC_BLOB
 *
 * @version:              struct version
 * @dev_iommu_handle:     pp iommu handles for secure/non secure modes
 * @cdm_iommu_handle:     pp CDM iommu handles for secure/non secure modes
 * @hw_fence_info_size:   size of the data pointed to by hw_fence_info_hdl
 *                        if the size is 0, hw fence info will not be populated
 *                        treated as non-fatal
 * @hw_fence_info_hdl:    Handle to the hw fence session data if applicable
 * @num_valid_params:     number of valid params
 * @valid_param_mask:     valid param mask
 * @params:               additional parameters for future usage
 * @num_hws:              Number of custom post filter HW cores supported
 *                        Indicates number of valid elements in hw_info array
 * @hw_info:              HW device info
 */
struct cam_pp_query_caps {
	__u32                     version;
	struct cam_iommu_handle   dev_iommu_handle;
	struct cam_iommu_handle   cdm_iommu_handle;
	__u32                     hw_fence_info_size;
	__u64                     hw_fence_info_hdl;
	__u32                     num_valid_params;
	__u32                     valid_param_mask;
	__u32                     params[3];
	__u32                     num_hws;
	struct cam_pp_dev_hw_info hw_info[CAM_PP_MAX_HW_DEV_TYPES];
};

/**
 * struct cam_pp_out_res_info - Post processor output resource info
 *
 * @version:           Struct version
 * @res_type:          Resource Type
 * @mode:              Secure/Non-secure mode for the port
 * @format:            Output resource format
 * @width:             Output width
 * @height:            Output Height
 * @alignment:         Alignment
 * @packer_format:     Packer format
 * @subsample_period:  Subsample period
 * @subsample_pattern: Subsample pattern
 * @pixel_pattern:     Pixel pattern
 * @num_valid_params:  Number of valid params
 * @valid_param_mask:  Mask to indicate valid params
 * @params:            Additional params if applicable
 *
 */
struct cam_pp_out_res_info {
	__u32 version;
	__u32 res_type;
	__u32 mode;
	__u32 format;
	__u32 width;
	__u32 height;
	__u32 alignment;
	__u32 packer_format;
	__u32 subsample_period;
	__u32 subsample_pattern;
	__u32 pixel_pattern;
	__u32 num_valid_params;
	__u32 valid_param_mask;
	__u32 params[7];
};

/**
 * struct cam_pp_in_res_info - Post processor input resource info
 *
 * @version:          Struct version
 * @res_type:         Resource type
 * @mode:             Secure/Non-secure mode for the port
 * @format:           Input resource format
 * @width:            Input width
 * @height:           Input Height
 * @pixel_pattern:    Pixel pattern
 * @pix_alignment:    Pixel Alignment
 * @unpacker_format:  Unpacker format
 * @max_stripe_size:  Max stripe size supported for this stream
 * @fps:              Frames per second
 * @num_valid_params: Number of valid params
 * @valid_param_mask: Mask to indicate valid params
 * @params:           Additional params if applicable
 *
 */
struct cam_pp_in_res_info {
	__u32 version;
	__u32 res_type;
	__u32 mode;
	__u32 format;
	__u32 width;
	__u32 height;
	__u32 pixel_pattern;
	__u32 pix_alignment;
	__u32 unpacker_format;
	__u32 max_stripe_size;
	__u32 fps;
	__u32 num_valid_params;
	__u32 valid_param_mask;
	__u32 params[7];
};

/**
 * struct cam_pp_acquire_dev_info - Post processor acquire dev info
 *
 * @version:             Struct version
 * @size:                Size of structure based on the port config
 * @device_type:         HW device type - custom for example
 * @stream_type:         RT/NRT/SRT
 * @stream_mode:         Secure/Non-Secure mode if applicable
 * @stream_name:         Stream name if any
 * @batch_size:          Batch size
 * @feature_flag:        Feature flag indicator
 * @nrt_stripes_for_arb: Num stripes to issue arb for NRT streams
 * @num_in_res:          Number of input resources
 * @num_out_res:         Number of output resources
 * @in_res_offset:       Offset within the structure for Input resource info
 *                       (Points to an array of cam_pp_in_res_info structures)
 * @out_res_offset:      Offset within the structure for Output resource info
 *                       (Points to an array of cam_pp_out_res_info structures)
 *
 */
struct cam_pp_acquire_dev_info {
	__u32                       version;
	__u32                       size;
	__u32                       device_type;
	__u32                       stream_type;
	__u32                       stream_mode;
	char                        stream_name[CAM_PP_STREAM_NAME_SIZE];
	__u32                       batch_size;
	__u32                       feature_flag;
	__u32                       nrt_stripes_for_arb;
	__u32                       num_in_res;
	__u32                       num_out_res;
	__u32                       in_res_offset;
	__u32                       out_res_offset;
};
#endif /* __UAPI_CAM_POSTPROCESSOR_DEFS_H__ */

/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef CAMERA_TOP_QUERY_HEADER_H
#define CAMERA_TOP_QUERY_HEADER_H

#define MAX_NUM_CAMERA_TOP_COMMON_RSVED              6
#define MAX_NUM_CAMERA_TOP_RSVED1                    2
#define MAX_NUM_CAMERA_TOP_RSVED2                    2
#define MAX_NUM_CAMERA_TOP_PHY_RSVED                 3
#define MAX_NUM_CAMERA_TOP_PHY                       16
#define MAX_NUM_SECURE_NONSECURE_ADDR_SPACE          2
#define MAX_NUM_CAMERA_TOP_CORE                      71
#define MAX_NUM_CAMERA_TOP_INTERFACE_RSVED           3
#define MAX_NUM_CAMERA_TOP_TITAN                     64
#define MAX_NUM_CAMERA_TOP_INTERFACE_RESERVED        320


/*
 * @CORE_NUM  :  reserve up to 71 Cores
 * @CORE_QUERY_NUM  :  number of query entries containing meaningful Core info
 * @PHY_NUM  :  Number of PHY's
 * @TFE_NUM  :  Number of TFE's
 */
struct _camera_top_core_num_1 {
	unsigned CORE_NUM        : 8;   //7:0
	unsigned CORE_QUERY_NUM  : 8;   //15:8
	unsigned UNUSED0         : 8;   //23:16
	unsigned PHY_NUM         : 4;   //27:24
	unsigned TFE_NUM         : 4;   //31:28
} __attribute((aligned(4)));

union CAMERA_TOP_CORE_NUM_1 {
	struct _camera_top_core_num_1  bits;
	uint32_t                       u32All;
} __attribute((aligned(4)));

/*
 * @OFE_NUM  :  Number of OFE's
 * @IPE_NUM  :  Number of IPE's
 * @ICP_NUM  :  Number of ICP's
 * @IFE_LITE_NUM  :  Number of IFE_LITE's
 * @CSID_NUM  :  Number of CSID
 * @CSID_LITE_NUM  :  Number of CSID_LITE
 */
struct _camera_top_core_num_2 {
	unsigned OFE_NUM        : 4;   //3:0
	unsigned IPE_NUM        : 4;   //7:4
	unsigned ICP_NUM        : 4;   //11:8
	unsigned IFE_LITE_NUM   : 8;   //19:12
	unsigned CSID_NUM       : 4;   //23:20
	unsigned CSID_LITE_NUM  : 8;   //31:24
} __attribute((aligned(4)));

union CAMERA_TOP_CORE_NUM_2 {
	struct _camera_top_core_num_2  bits;
	uint32_t                       u32All;
} __attribute((aligned(4)));

/*
 * @CDM_NUM  :  Number of CDM
 * @TPG_NUM  :  Number of TPG
 * @JPEG_NUM  :  Number of JPEG
 * @JPEG_NUM_ENCODER  :  Number of JPEG Encoder
 * @JPEG_NUM_DMA  :  Number of JPEG DMA
 * @CCI_NUM  :  Number of CCI's
 * @CCI_I2C_NUM  :  Number of I2C Masters
 * @ASC_NUM  :  Number of ASCs
 */
struct _camera_top_core_num_3 {
	unsigned CDM_NUM           : 4;   //3:0
	unsigned TPG_NUM           : 4;   //7:4
	unsigned JPEG_NUM          : 4;   //11:8
	unsigned JPEG_NUM_ENCODER  : 4;   //15:12
	unsigned JPEG_NUM_DMA      : 4;   //19:16
	unsigned CCI_NUM           : 4;   //23:20
	unsigned CCI_I2C_NUM       : 4;   //27:24
	unsigned ASC_NUM           : 4;   //31:28
} __attribute((aligned(4)));

union CAMERA_TOP_CORE_NUM_3 {
	struct _camera_top_core_num_3  bits;
	uint32_t                       u32All;
} __attribute((aligned(4)));

/*
 * @CRE_NUM  :  Number of CRE's
 * @CPP_NUM  :  Number of CPP's
 */
struct _camera_top_core_num_4 {
	unsigned CRE_NUM   : 4;   //3:0
	unsigned CPP_NUM  : 4;   //7:4
	unsigned UNUSED0   : 24;  //31:8
} __attribute((aligned(4)));

union CAMERA_TOP_CORE_NUM_4 {
	struct _camera_top_core_num_4  bits;
	uint32_t                       u32All;
} __attribute((aligned(4)));

/*
 * @NRT_DRV  :  NRT DRV present or not
 * @RT_DRV  :  RT DRV present or not
 * @I3C  :  I3c feature present or not
 * @TITAN_POWER_RAIL_MM  :  Titan power rail
 * @TITAN_POWER_RAIL_CX  :  Titan power rail
 * @TITAN_SPLIT_RAIL  :  Titan split rail present means both MM and CX
 * @CAMNOC_SPLIT  :  Camnoc split present or not
 */
struct _camera_top_features {
	unsigned NRT_DRV              : 1;   //0:0
	unsigned RT_DRV               : 1;   //1:1
	unsigned I3C                  : 1;   //2:2
	unsigned TITAN_POWER_RAIL_MM  : 1;   //3:3
	unsigned TITAN_POWER_RAIL_CX  : 1;   //4:4
	unsigned TITAN_SPLIT_RAIL     : 1;   //5:5
	unsigned CAMNOC_SPLIT         : 1;   //6:6
	unsigned UNUSED0              : 25;  //31:7
} __attribute((aligned(4)));

union CAMERA_TOP_FEATURES {
	struct _camera_top_features  bits;
	uint32_t                     u32All;
} __attribute((aligned(4)));

/*
 * @PHY_LANE_BASED  :  Phy lane based security
 * @PHY_DOMAIN_ID_BASED  :  Phy domain ID based security
 * @RT_ACCESS_CUSTOM_PROTECTION  :  Whether RT access is custom protection
 * @RT_ACCESS_XPU_PROTECTION  :  Whether RT access is XPU protection
 * @ICP_ACCESS_PROTECTION  :  ICP access protection present or not
 * @ICP_ACCESS_CUSTOM_PROTECTION  :  ICP access custom protection present or not
 * @CP_MAPPING_SCHEME_HARDCODED  :  Whether CP mapping scheme hardcoded
 * @CP_MAPPING_SCHEME_GENERIC  :  Whether CP mapping scheme generic
 */
struct _camera_top_security {
	unsigned PHY_LANE_BASED                : 1;   //0:0
	unsigned PHY_DOMAIN_ID_BASED           : 1;   //1:1
	unsigned RT_ACCESS_CUSTOM_PROTECTION   : 1;   //2:2
	unsigned RT_ACCESS_XPU_PROTECTION      : 1;   //3:3
	unsigned ICP_ACCESS_PROTECTION         : 1;   //4:4
	unsigned ICP_ACCESS_CUSTOM_PROTECTION  : 1;   //5:5
	unsigned CP_MAPPING_SCHEME_HARDCODED   : 1;   //6:6
	unsigned CP_MAPPING_SCHEME_GENERIC     : 1;   //7:7
	unsigned UNUSED0                       : 24;  //31:8
} __attribute((aligned(4)));

union CAMERA_TOP_SECURITY {
	struct _camera_top_security  bits;
	uint32_t                     u32All;
} __attribute((aligned(4)));

/*
 * @VALID  :  PHY valid or not
 * @CPHY_DATA_RATE  :  CPHY data rate - 1.2gbps
 * @DPHY_DATA_RATE  :  DPHY data rate - 3.5 gbps
 * @POWER_RAIL  :  Phy is on which power rail. MXA or MXC
 * @EFUSE_VALID  :  Phy have efuse or not
 * @AON  :  PHY Is always ON or not
 */
struct _camera_top_phy_specific {
	unsigned VALID           : 1;   //0:0
	unsigned UNUSED0         : 7;   //7:1
	unsigned CPHY_DATA_RATE  : 4;   //11:8
	unsigned DPHY_DATA_RATE  : 4;   //15:12
	unsigned POWER_RAIL      : 4;   //19:16
	unsigned EFUSE_VALID     : 1;   //20:20
	unsigned AON             : 1;   //21:21
	unsigned UNUSED1         : 10;  //31:22
} __attribute((aligned(4)));

union CAMERA_TOP_PHY_SPECIFIC {
	struct _camera_top_phy_specific  bits;
	uint32_t                         u32All;
} __attribute((aligned(4)));

/*
 * @CPHY_VERSION_REV  :  Cphy version revision
 * @CPHY_VERSION_GEN  :  Cphy version generation
 */
struct _camera_top_cphy_gr {
	unsigned CPHY_VERSION_REV  : 16;  //15:0
	unsigned CPHY_VERSION_GEN  : 16;  //31:16
} __attribute((aligned(4)));

union CAMERA_TOP_CPHY_GR {
	struct _camera_top_cphy_gr  bits;
	uint32_t                    u32All;
} __attribute((aligned(4)));

/*
 * @DPHY_VERSION_REV  :  Dphy version revision
 * @DPHY_VERSION_GEN  :  Dphy version generation
 */
struct _camera_top_dphy_gr {
	unsigned DPHY_VERSION_REV  : 16;  //15:0
	unsigned DPHY_VERSION_GEN  : 16;  //31:16
} __attribute((aligned(4)));

union CAMERA_TOP_DPHY_GR {
	struct _camera_top_dphy_gr  bits;
	uint32_t                    u32All;
} __attribute((aligned(4)));

/*
 * @VALID  :  whether this Core is present in this chip
 * @TYPE  :  specifies Core ID, unique per core
 * @EFUSE  :  Efuse present or not for the core
 * @POWER_COLLAPSE  :  Core is power collapsible or not
 */
struct _camera_top_core_specific {
	unsigned VALID           : 1;   //0:0
	unsigned UNUSED0         : 3;   //3:1
	unsigned TYPE            : 8;   //11:4
	unsigned UNUSED1         : 8;   //19:12
	unsigned EFUSE           : 1;   //20:20
	unsigned POWER_COLLAPSE  : 1;   //21:21
	unsigned UNUSED2         : 10;  //31:22
} __attribute((aligned(4)));

union CAMERA_TOP_CORE_SPECIFIC {
	struct _camera_top_core_specific  bits;
	uint32_t                          u32All;
} __attribute((aligned(4)));

/*
 * @CDM_SUPPORT  :  CDM support is pressent or not for that core
 * @CDM_CONNECTION_MAP  :  Connected to which CDM
 */
struct _camera_top_core_cdm_specific {
	unsigned CDM_SUPPORT         : 1;   //0:0
	unsigned UNUSED0             : 3;   //3:1
	unsigned CDM_CONNECTION_MAP  : 16;  //19:4
	unsigned UNUSED1             : 12;  //31:20
} __attribute((aligned(4)));

union CAMERA_TOP_CORE_CDM_SPECIFIC {
	struct _camera_top_core_cdm_specific  bits;
	uint32_t                              u32All;
} __attribute((aligned(4)));

/*
 * @ADDR_SPACE  :  Address Space of the core
 */
struct _camera_top_core_addr_space {
	unsigned ADDR_SPACE  : 16;  //15:0
	unsigned UNUSED0     : 16;  //31:16
} __attribute((aligned(4)));

union CAMERA_TOP_CORE_ADDR_SPACE {
	struct _camera_top_core_addr_space  bits;
	uint32_t                            u32All;
} __attribute((aligned(4)));

/*
 * @INTERFACE_VALID  :  Titan interface valid or not
 * @INTERFACE_ID  :  Titan interface ID. Refer to Enum sheet
 * @INTERFACE_TYPE  :  Type of interface
 */
struct _camera_top_hw_sw_interface {
	unsigned INTERFACE_VALID  : 1;   //0:0
	unsigned UNUSED0          : 3;   //3:1
	unsigned INTERFACE_ID     : 8;   //11:4
	unsigned INTERFACE_TYPE   : 4;   //15:12
	unsigned UNUSED1          : 16;  //31:16
} __attribute((aligned(4)));

union CAMERA_TOP_HW_SW_INTERFACE {
	struct _camera_top_hw_sw_interface  bits;
	uint32_t                            u32All;
} __attribute((aligned(4)));

/*
 * @STEP  :  Version of interface
 * @REV  :  Version of interface
 * @GEN  :  Version of interface
 */
struct _camera_top_interface_version {
	unsigned STEP  : 12;  //11:0
	unsigned REV   : 8;   //19:12
	unsigned GEN   : 12;  //31:20
} __attribute((aligned(4)));

union CAMERA_TOP_INTERFACE_VERSION {
	struct _camera_top_interface_version  bits;
	uint32_t                              u32All;
} __attribute((aligned(4)));


/*
 * @phy_rsved  :  Reserved
 */
struct CAMERA_TOP_PHY {
	union CAMERA_TOP_PHY_SPECIFIC   phy_specific;
	union CAMERA_TOP_CPHY_GR        cphy_gr;
	union CAMERA_TOP_DPHY_GR        dphy_gr;
	uint32_t                        phy_rsved[MAX_NUM_CAMERA_TOP_PHY_RSVED];
} __attribute((aligned(4)));

/*
 * @core_base_addr  :  Starting address of the core
 * @core_secure_base_addr_offset  :  Starting Address of Secure Portion
 * @core_nonsecure_base_addr_offset  :  Starting Address of Non-Secure Portion
 * @core_secure_nonsecure_addr_space  :  Bits 31 to 16 , holding address space for
 *                                       non-secure, Bits 15 to 0 holding address space for secure
 * @core_rsved  :  Reserved
 */
struct CAMERA_TOP_CORE {
	union CAMERA_TOP_CORE_SPECIFIC       core_specific;
	uint32_t                             core_base_addr;
	union CAMERA_TOP_CORE_CDM_SPECIFIC   core_cdm_specific;
	union CAMERA_TOP_CORE_ADDR_SPACE     core_addr_space;
	uint32_t                             core_secure_base_addr_offset;
	uint32_t                             core_nonsecure_base_addr_offset;
	uint16_t             core_secure_nonsecure_addr_space[MAX_NUM_SECURE_NONSECURE_ADDR_SPACE];
	uint32_t                             core_rsved;
} __aligned(4);

/*
 * @titan_interface_rsved  :  Reserved
 */
struct CAMERA_TOP_TITAN {
	union CAMERA_TOP_HW_SW_INTERFACE    hw_sw_interface;
	union CAMERA_TOP_INTERFACE_VERSION  interface_version;
	uint32_t                        titan_interface_rsved[MAX_NUM_CAMERA_TOP_INTERFACE_RSVED];
} __aligned(4);


/*
 * @common_rsved  :  Reserved for general titan
 * @titan_main_corner_supported  :
 * @titan_asc_corner_supported  :
 * @rsved1  : Reserved
 * @security : camera top security
 * @rsved2  : Reserved
 * @titan_interface_reserved  :  Reserved for 64 more interfaces
 */
struct CAMERA_TOP_QUERY {
	union CAMERA_TOP_CORE_NUM_1     core_num_1;
	union CAMERA_TOP_CORE_NUM_2     core_num_2;
	union CAMERA_TOP_CORE_NUM_3     core_num_3;
	union CAMERA_TOP_CORE_NUM_4     core_num_4;
	uint32_t                  common_rsved[MAX_NUM_CAMERA_TOP_COMMON_RSVED];
	union CAMERA_TOP_FEATURES       features;
	uint32_t                  titan_main_corner_supported;
	uint32_t                  titan_asc_corner_supported;
	uint32_t                  rsved1[MAX_NUM_CAMERA_TOP_RSVED1];
	union CAMERA_TOP_SECURITY       security;
	uint32_t                  rsved2[MAX_NUM_CAMERA_TOP_RSVED2];
	struct CAMERA_TOP_PHY     phy[MAX_NUM_CAMERA_TOP_PHY];
	struct CAMERA_TOP_CORE    core[MAX_NUM_CAMERA_TOP_CORE];
	struct CAMERA_TOP_TITAN   titan[MAX_NUM_CAMERA_TOP_TITAN];
	uint32_t                  titan_interface_reserved[MAX_NUM_CAMERA_TOP_INTERFACE_RESERVED];
} __aligned(4);

/*
 * Interface ID definitions
 */
enum CAMERA_TOP_INTERFACE_ID {
	ASC                = 0,
	BUS                = 1,
	CDM                = 2,
	CLC_COMMON         = 3,
	CP                 = 4,
	CRE                = 5,
	CSI_RX             = 6,
	HFI_COMMUNICATION  = 7,
	IQ_CLCS            = 8,
	JPEG               = 9,
	NRT_CONTROL_CFG    = 10,
	PHY                = 11,
	POWER              = 12,
	RT_CONTROL_CFG     = 13,
	SENSOR_CFG         = 14,
	STATS_CLCS         = 15,
	TPG                = 16,
	CAM_CC             = 17,
	CAMNOC             = 18,
	DEBUG              = 19,
	PIPELINE_TOPOLOGY  = 20
};

/*
 * Interface type definition
 */
enum CAMERA_TOP_INTERFACE_TYPE {
	CONTROLLED  = 0,
	MANAGED     = 1
};

/*
 * Each bit in corresponding parameter indicates which core connected to which CDM
 */
enum CAMERA_TOP_CDM_CONNECTION_MAP {
	CDM_0     = 0,
	CDM_1     = 1,
	CDM_2     = 2,
	CDM_3     = 3,
	CDM_4     = 4,
	IPE_CDM   = 5,
	OFE_CDM   = 6,
	SQPF_CDM  = 7
};

/*
 * PHY ID definitions
 */
enum CAMERA_TOP_PHY_ID {
	PHY0  = 0,
	PHY1  = 1,
	PHY2  = 2,
	PHY3  = 3,
	PHY4  = 4,
	PHY5  = 5
};

/*
 * Core Type Definitions
 */
enum CAMERA_TOP_CORE_TYPE {
	CORE_TYPE_TFE         = 0,
	CORE_TYPE_ICP         = 1,
	CORE_TYPE_IFE_LITE    = 2,
	CORE_TYPE_IPE         = 3,
	CORE_TYPE_OFE         = 4,
	CORE_TYPE_SQPF        = 5,
	CORE_TYPE_JPEG_ENC    = 6,
	CORE_TYPE_JPEG_DMA    = 7,
	CORE_TYPE_CRE         = 8,
	CORE_TYPE_CSID        = 9,
	CORE_TYPE_TPG         = 10,
	CORE_TYPE_CCI         = 11,
	CORE_TYPE_CDM         = 12,
	CORE_TYPE_RSCC        = 13,
	CORE_TYPE_CAMNOC_RT   = 14,
	CORE_TYPE_CAMNOC_NRT  = 15,
	CORE_TYPE_CAMNOC_PDX  = 16,
	CORE_TYPE_CAM_CC      = 17,
	CORE_TYPE_XPU         = 18,
	CORE_TYPE_PHY         = 19
};

/*
 * Core ID definitions
 */
enum CAMERA_TOP_CORE_ID {
	CORE_ID_TFE_0              = 0,
	CORE_ID_TFE_1              = 1,
	CORE_ID_TFE_2              = 2,
	CORE_ID_ICP_0              = 3,
	CORE_ID_ICP_1              = 4,
	CORE_ID_IFE_LITE_0         = 5,
	CORE_ID_IFE_LITE_1         = 6,
	CORE_ID_CSID_0             = 7,
	CORE_ID_CSID_1             = 8,
	CORE_ID_CSID_2             = 9,
	CORE_ID_TPG_0              = 10,
	CORE_ID_TPG_1              = 11,
	CORE_ID_TPG_2              = 12,
	CORE_ID_CDM_0              = 13,
	CORE_ID_CDM_1              = 14,
	CORE_ID_CDM_2              = 15,
	CORE_ID_CDM_3              = 16,
	CORE_ID_CDM_4              = 17,
	CORE_ID_CCI                = 18,
	CORE_ID_CCI_1              = 19,
	CORE_ID_CCI_2              = 20,
	CORE_ID_JPEG_ENC           = 21,
	CORE_ID_JPEC_DMA           = 22,
	CORE_ID_IPE                = 23,
	CORE_ID_OFE                = 24,
	CORE_ID_SQPF               = 25,
	CORE_ID_CRE                = 26,
	CORE_ID_RSCC               = 27,
	CORE_ID_CAMNOC_RT          = 28,
	CORE_ID_CAMNOC_NRT         = 29,
	CORE_ID_CAMNOC_PDX         = 30,
	CORE_ID_CAM_CC             = 31,
	CORE_ID_XPU                = 32,
	CORE_ID_PHY_0              = 33,
	CORE_ID_PHY_1              = 34,
	CORE_ID_PHY_2              = 35,
	CORE_ID_PHY_3              = 36,
	CORE_ID_PHY_4              = 37,
	CORE_ID_PHY_5              = 38,
	CORE_ID_CAMERA_TOP_SECURE  = 69,
	CORE_ID_CAMERA_TOP         = 70
};

/*
 * Each bit in corresponding parameter indicates which corner is supported
 */
enum CAMERA_TOP_TITAN_MAIN_CORNER_SUPPORTED {
	MAIN_TURBO_FREQ     = 0,
	MAIN_NOM_FREQ       = 1,
	MAIN_SVS_L1_FREQ    = 2,
	MAIN_SVS_FREQ       = 3,
	MAIN_LOWSVS_FREQ    = 4,
	MAIN_LOWSVS_D1      = 5,
	MAIN_LOWSVS_D2      = 6,
	MAIN_LOWSVS_D3      = 7,
	MAIN_TURBO_L1_FREQ  = 8,
	MAIN_MINSVS_FREQ    = 9
};

/*
 * Each bit in corresponding parameter indicates which corner supported by ASC
 */
enum CAMERA_TOP_TITAN_ASC_CORNER_SUPPORTED {
	ASC_TURBO_FREQ     = 0,
	ASC_NOM_FREQ       = 1,
	ASC_SVS_L1_FREQ    = 2,
	ASC_SVS_FREQ       = 3,
	ASC_LOWSVS_FREQ    = 4,
	ASC_LOWSVS_D1      = 5,
	ASC_LOWSVS_D2      = 6,
	ASC_LOWSVS_D3      = 7,
	ASC_TURBO_L1_FREQ  = 8,
	ASC_MINSVS_FREQ    = 9
};

enum CAMERA_TOP_CPHY_DATA_RATE {
	GBPS_1P2  = 0
};

enum CAMERA_TOP_DPHY_DATA_RATE {
	GBPS_3P5  = 0
};

enum CAMERA_TOP_PHY_POWER_RAIL {
	MXA  = 0,
	MXC  = 1
};

enum CAMERA_TOP_SECURE_NONSECURE_ADDR_SPACE {
	SECURE_ADDR_SPACE     = 0,
	NONSECURE_ADDR_SPACE  = 1
};

#endif  //CAMERA_TOP_QUERY_HEADER_H

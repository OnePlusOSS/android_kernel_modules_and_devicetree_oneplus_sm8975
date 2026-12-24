/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef CAMNOC_COMMON_QUERY_HEADER_H
#define CAMNOC_COMMON_QUERY_HEADER_H

#define MAX_NUM_CAMNOC_COMMON_NIU_RSVD  5
#define MAX_NUM_CAMNOC_COMMON_NIU       28
#define MAX_NUM_CAMNOC_COMMON_RSVD      18
#define MAX_NUM_CAMNOC_COMMON_NIU_PORT  8

#pragma pack(push, 1)

/**
 * _camnoc_bus_info_0: Encapsulates bus information
 *
 * @INITIDBASE: INITBASE provides the starting INITID of the NIU.
 *     SW should use the INITID Base and NUM_MSF_PORTS field to
 *     calculate the sequential INITIDs for that NIU.
 *     If NUM_MSF_PORTS is 0, no connection is present and the
 *     INITIDBASE is not valid.
 *     For ex: INITIDs=[5, 6, 7, 8, 9, 10] for RT_WR_0 if NUM_MSF_PORTS=6
 *     and INITID BASE=5
 * @MIDBASE: MIDBASE provides the starting MID of the NIU Streams.
 *     SW should use the MID BASE, PORT MAPPING INFO from Camnoc LUT
 *     and SID, MSF_PORT_ID from Bus LUT to calculate MID for each stream.
 * @OT: Provides Max Outstanding Transactions supported for the NIU.
 * @BUS_WIDTH: Provides Max width of MSF Data Bus. Value = 'N-1'
 *     where N represents the Max MSF Bus Width
 */
struct _camnoc_common_info_0 {
	unsigned INITIDBASE  : 8;   //7:0
	unsigned MIDBASE     : 8;   //15:8
	unsigned OT          : 8;   //23:16
	unsigned BUS_WIDTH   : 8;   //31:24
} __attribute((aligned(4)));

union CAMNOC_COMMON_INFO_0 {
	struct _camnoc_common_info_0  bits;
	uint32_t                      u32All;
};

/**
 * _camnoc_common_info_1: max latency buffer and num msf ports
 *
 * @BUFFER:	Captures the max latency buffer allocated for NIU (in KBs)
 * @NUM_MSF_PORTS: Captures the Number of MSF Ports connected to the NIU;
 *     always =< 8
 */
struct _camnoc_common_info_1 {
	unsigned BUFFER         : 16;  //15:0
	unsigned NUM_MSF_PORTS  : 16;  //31:16
} __attribute((aligned(4)));

union CAMNOC_COMMON_INFO_1 {
	struct _camnoc_common_info_1  bits;
	uint32_t                      u32All;
};

/**
 * _camnoc_common_niu_to_mnoc: Port mapping connected to MNOC
 *
 * @TO_MNOC: 8-bit, each index representing 1 QNS Port Each.
 *     This field mentions which QNS_PORT is the NIU connected to.
 *     For example {6'b0, 1, 1} represents that the NIU is connected
 *     to Port 0 and 1 and that QNS_PORT0 and QNS_PORT1 are
 *     interleaved
 * @UNUSED0: unused
 */
struct _camnoc_common_niu_to_mnoc {
	unsigned TO_MNOC  : 8;   //7:0
	unsigned UNUSED0  : 24;  //31:8
} __attribute((aligned(4)));

union CAMNOC_COMMON_NIU_TO_MNOC {
	struct _camnoc_common_niu_to_mnoc  bits;
	uint32_t                           u32All;
};

/**
 * _camnoc_common_port: handles port mapping
 *
 * @TYPE: Provides info regarding the which instance of the core is
 *    connected to the NIU using NIU Port. TYPE indicates RD/WR/RD-WR
 * @MSF_ID: Provides info regarding the which instance of the core
 *    is connected to the NIU using NIU Port.MSF_ID indicates
 *    4-bit MSF PORT ID>
 * @CORE_INSTANCE: Provides info regarding the which instance of the
 *    core is connected to the NIU using NIU Port.CORE_INSTANCE
 *    indicates 8-bit core instance
 * @CORE_TYPE: Provides info regarding the which instance of the core
 *    is connected to the NIU using NIU Port.CORE_TYPE indicates 8 bit
 *    core type.
 * @UNUSED0: unused
 */
struct _camnoc_common_port {
	unsigned TYPE           : 2;   //1:0
	unsigned MSF_ID         : 4;   //5:2
	unsigned CORE_INSTANCE  : 8;   //13:6
	unsigned CORE_TYPE      : 8;   //21:14
	unsigned UNUSED0        : 10;  //31:22
} __attribute((aligned(4)));

union CAMNOC_COMMON_PORT {
	struct _camnoc_common_port  bits;
	uint32_t                    u32All;
};


/**
 * struct CAMNOC_COMMON_NIU: Holds NIU specific info.
 *
 * @info_0: Bus information like mid, initid
 * @info_1: Latency buffer and max msf ports info
 * @niu_to_mnoc: port mappig connected to MNOC
 * @port: Port mapping hanldes
 * @niu_rsvd: Fields Reserved for Future Expansion
 */
struct CAMNOC_COMMON_NIU {
	union CAMNOC_COMMON_INFO_0        info_0;
	union CAMNOC_COMMON_INFO_1        info_1;
	union CAMNOC_COMMON_NIU_TO_MNOC   niu_to_mnoc;
	union CAMNOC_COMMON_PORT          port[MAX_NUM_CAMNOC_COMMON_NIU_PORT];
	uint32_t                          niu_rsvd[MAX_NUM_CAMNOC_COMMON_NIU_RSVD];
} __attribute((aligned(4)));


/**
 * camnoc_query_lut: encapsulates CPAS CAMNOC Query info
 *
 * @niu_type: Each bit index represents the NIU ID.
 *     Each bit value represents the type of NIU (RD/WR/RD-WR).
 *     {8'b0 for RD_WR, 12'b0 for WR, 12'b0 for RD}
 * @ubwc_encoder_present: Create a NIU Mapping and based on that update the Encoder/Decoder
 *     count. {8-BIT RD-WR NIUs, 12-BIT RD NIUs, 12-BIT WR NIUs}
 *     e.g. {8'b0, 12'b0, 11'b0, 1'b1}
 * @ubwc_decoder_present: Create a NIU Mapping and based on that update the Encoder/Decoder
 *     count. {8-BIT RD-WR NIUs, 12-BIT RD NIUs, 12-BIT WR NIUs}
 *     e.g. {8'b0, 12'b0, 11'b0, 1'b1}
 * @niu: This fields holds Camnoc Tree connections.
 * @ubwc_version: UBWC block version.
 * @rsvd: Reserved free entries for future use.
 */

struct CAMNOC_COMMON_QUERY {
	uint32_t                   niu_type;
	uint32_t                   ubwc_encoder_present;
	uint32_t                   ubwc_decoder_present;
	struct CAMNOC_COMMON_NIU   niu[MAX_NUM_CAMNOC_COMMON_NIU];
	uint32_t                   ubwc_version;
	uint32_t                   rsvd[MAX_NUM_CAMNOC_COMMON_RSVD];
} __attribute((aligned(4)));

#pragma pack(pop)

/*
 * NIU Port type
 */
enum CAMNOC_COMMON_NIU_PORT_TYPE {
	RD       = 0,
	WR       = 1,
	RD_WR    = 2,
	RESERVE  = 3
};


#endif  //CAMNOC_COMMON_QUERY_HEADER_H

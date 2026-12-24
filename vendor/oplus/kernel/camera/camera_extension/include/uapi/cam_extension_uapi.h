#ifndef _CAM_EXTENSION_UAPI_H_
#define _CAM_EXTENSION_UAPI_H_

#define CAM_STATE_MONITOR_MAX_ENTRIES		600
#define CAM_EXTENSION_MONITOR_DUMP_STR_MAX	((CAM_STATE_MONITOR_MAX_ENTRIES + 200) * 152)
#define CAM_SENSOR_PROBE_OTP_CMD      (CAM_COMMON_OPCODE_MAX + 2)

struct extension_control {
	__u32        op_code;
	__u32        size;
	__u64        reserved;
	__u64        handle;
};

struct monitor_check {
	__u32				camera_feature_inuse_mask;	// Functions in use.
	__u32        			count_inuse_clock;		// Reference count of clock.
	__u32        			count_inuse_regulator;		// Reference count of rgltr.
	__u32        			count_enabled_regulator;	// Actual num of rgltr enabled.
	bool				check_pass;
};

#define CAM_EXTENSION_GENERIC_BASE			0x10
#define CAM_EXTENSION_OPCODE_MONITOR_CHECK		(CAM_EXTENSION_GENERIC_BASE + 0x1)
#define CAM_EXTENSION_OPCODE_MONITOR_DUMP		(CAM_EXTENSION_GENERIC_BASE + 0x2)
#define CAM_EXTENSION_OPCODE_CDSPRM_CHECK		(CAM_EXTENSION_GENERIC_BASE + 0x3)

#define DCVS_CLIENTS_TABLE_SIZE				15

/* Aggregated DCVS information */
struct dcvs_agg_info {
	__u8 core_min_corner;
	__u8 core_max_corner;
	__u8 core_target_corner;
	__u8 bus_min_corner;
	__u8 bus_max_corner;
	__u8 bus_target_corner;
	__u8 dcvs_policy;
	__u8 dcvs_state;
	__u32 core_clk_vote_mhz;
	__u32 bus_clk_vote_mhz;
	__u32 hmx_target_corner;
	__u32 hmx_min_corner;
	__u32 hmx_max_corner;
	__u32 hmx_freq_mhz;
	__u32 hmx_floor_freq_mhz;
	__u32 hmx_freq_from_q6_corner_mhz;
	__u32 hmx_clock_mhz;
	__u8 ceng_target_corner;
	__u8 ceng_min_corner;
	__u8 ceng_max_corner;
	__u8 ceng_perf_mode;
	__u64 ceng_ib;			/* Instantaneous BW in bytes per second */
	__u32 ceng_ab;			/* Average BW in bytes per second */
	__u32 ceng_clock_mhz;
	__u32 sleep_latency;		/* in microseconds */
	__u32 sleep_latency_override;	/* in microseconds */
	__u32 final_sleep_latency_vote;	/* in microseconds */
	__u32 lpm_state;
	__u8 hmx_power;		/* 0: OFF, 1: ON */
	__u8 core_perf_mode;		/* 0: HIGH, 1: LOW */
	__u8 bus_perf_mode;		/* 0: HIGH, 1: LOW */
	__u8 hmx_perf_mode;		/* 0: HIGH, 1: LOW */
};

/* HMX parameters for each client */
struct dcvs_client_hmx_params {
	__u8 power_up;			/* 0: OFF, 1: ON */
	__u8 set_clock;		/* 0: not set, 1: set */
	__u8 pick_default;		/* 0: FALSE, 1: TRUE */
	__u32 freq_mhz;
	__u32 floor_freq_mhz;
	__u32 target_corner;
	__u32 min_corner;
	__u32 max_corner;
	__u8 perf_mode;		/* 0: HIGH, 1: LOW */
	__u32 freq_mhz_from_q6_corner;
};

/* CENG parameters for each client */
struct dcvs_client_ceng_params {
	__u32 target_corner;
	__u32 min_corner;
	__u32 max_corner;
	__u64 bwBytePerSec;
	__u32 busbwUsagePercentage;
	__u8 perf_mode;		/* 0: HIGH, 1: LOW */
};

/* DCVS client vote information */
struct dcvs_client_info {
	__u8 libname[64];
	struct dcvs_client_hmx_params hmx_params;
	struct dcvs_client_ceng_params ceng_params;
	__u32 pid;
	__u32 client_id;
	__u32 tid;
	__u8 dcvs_enable;		/* 0: DISABLED, 1: ENABLED */
	__u8 set_latency;		/* 0: not set, 1: set */
	__u32 latency;			/* in microseconds */
	__u32 client_class;
	__u32 dcvs_policy;
	__u8 set_core_params;		/* 0: not set, 1: set */
	__u8 core_target_corner;
	__u8 core_min_corner;
	__u8 core_max_corner;
	__u8 set_bus_params;		/* 0: not set, 1: set */
	__u8 bus_target_corner;
	__u8 bus_min_corner;
	__u8 bus_max_corner;
	__u32 mips_mipsPerThread;
	__u32 mips_mipsTotal;
	__u64 mips_bwBytePerSec;
	__u32 mips_busbwUsagePercentage;
	__u32 mips_latency;		/* in microseconds */
	__u8 mips_set_mips;		/* 0: not set, 1: set */
	__u8 mips_set_bus_bw;		/* 0: not set, 1: set */
	__u8 mips_set_latency;		/* 0: not set, 1: set */
	__u8 set_sleep_disable;	/* 0: not set, 1: set */
	__u8 sleep_disable;
	__u8 core_perf_mode;		/* 0: HIGH, 1: LOW */
	__u8 bus_perf_mode;		/* 0: HIGH, 1: LOW */
};

/* DCVS clients information */
struct dcvs_clients_info {
	__u32 num_clients;
	struct dcvs_agg_info agg_info;
	struct dcvs_client_info clients[DCVS_CLIENTS_TABLE_SIZE];
};

// ioctl type
#define	CAM_EXTENSION_IOC_MAGIC			'X'

// ioctl nr
#define	IOC_GENERIC				(0)

#define	CAM_EXTENSION_IOC_GENERIC		_IOR(CAM_EXTENSION_IOC_MAGIC, IOC_GENERIC, struct extension_control)

// #define CAM_EXTENSION_CMD_DUMP			(_IOC(_IOC_READ, CAM_EXTENSION_IOC_MAGIC, IOC_NR_RD_MONITOR, 0))

#endif

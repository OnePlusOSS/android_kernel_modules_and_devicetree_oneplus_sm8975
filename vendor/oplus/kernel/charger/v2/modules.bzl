load("//build/kernel/kleaf:kernel.bzl", "ddk_headers")
load("//build/kernel/kleaf:hermetic_tools.bzl", "hermetic_genrule")
load("//build/kernel/oplus:oplus_modules_define.bzl",
    "oplus_ddk_get_kernel_version",
    "bazel_support_platform")
load("//build/kernel/oplus:oplus_modules_dist.bzl", "ddk_copy_to_dist_dir")

load(":kleaf-scripts/module_register.bzl", "define_oplus_chg_modules")
load(":kleaf-scripts/prebuild.bzl", "oplus_chg_ic_prebuild")

conditional_ko_deps = {
    "CONFIG_OPLUS_ADSP_CHARGER": {
        True: [
            "//soc-repo:{target_variant}/drivers/soc/qcom/panel_event_notifier",
            "//soc-repo:{target_variant}/drivers/soc/qcom/qti_pmic_glink",
            "//soc-repo:{target_variant}/drivers/soc/qcom/pdr_interface",
            "//soc-repo:{target_variant}/drivers/soc/qcom/qmi_helpers",
            "//soc-repo:{target_variant}/drivers/remoteproc/rproc_qcom_common",
            "//soc-repo:{target_variant}/drivers/rpmsg/qcom_smd",
            "//soc-repo:{target_variant}/drivers/rpmsg/qcom_glink_smem",
            "//soc-repo:{target_variant}/drivers/rpmsg/qcom_glink",
            "//soc-repo:{target_variant}/kernel/trace/qcom_ipc_logging",
            "//soc-repo:{target_variant}/drivers/soc/qcom/minidump",
            "//soc-repo:{target_variant}/drivers/soc/qcom/smem",
            "//soc-repo:{target_variant}/drivers/soc/qcom/debug_symbol",
            "//soc-repo:{target_variant}/drivers/dma-buf/heaps/qcom_dma_heaps",
            "//soc-repo:{target_variant}/drivers/iommu/msm_dma_iommu_mapping",
            "//soc-repo:{target_variant}/drivers/soc/qcom/mem_buf/mem_buf_dev",
            "//soc-repo:{target_variant}/drivers/soc/qcom/secure_buffer",
            "//soc-repo:{target_variant}/drivers/firmware/qcom/qcom-scm",
            "//soc-repo:{target_variant}/drivers/virt/gunyah/gh_rm_drv",
            "//soc-repo:{target_variant}/drivers/virt/gunyah/gh_msgq",
            "//soc-repo:{target_variant}/drivers/virt/gunyah/gh_dbl",
            "//soc-repo:{target_variant}/arch/arm64/gunyah/gh_arm_drv",
        ],
    },
    "CONFIG_OPLUS_CHG_TEST_KIT": {
        True: [
            "{target_variant}_test-kit"
        ],
    },
    "CONFIG_OPLUS_DYNAMIC_CONFIG": {
        True: [
            "{target_variant}_oplus_cfg"
        ],
    },
    "CONFIG_OPLUS_UFCS_CLASS": {
        True: [
            "{target_variant}_ufcs_class"
        ],
    },
    "CONFIG_OPLUS_OCPB": {
        True: [
            "{target_variant}_oplus_ocpb",
        ],
    },
    "CONFIG_DISABLE_OPLUS_FUNCTION": {
        False: [
            "//vendor/oplus/kernel/device_info/device_info/bazel:device_info",
            "//vendor/oplus/kernel/boot:oplus_bsp_bootmode",
            "//vendor/oplus/kernel/boot:oplus_bsp_boot_projectinfo",
            "//vendor/oplus/kernel/touchpanel/kernelFwUpdate/bazel:oplus_bsp_fw_update",
        ],
    },
    "CONFIG_OPLUS_MAGCVR_NOTIFY": {
        True: [
            "//vendor/oplus/kernel/device_info/magtransfer:oplus_magcvr_notify",
        ],
    },
    "CONFIG_OPLUS_FEATURE_FEEDBACK": {
        True: [
             "//vendor/oplus/kernel/dft/bazel:oplus_bsp_dft_kernel_fb",
        ],
    },
    "CONFIG_OPLUS_FEATURE_OLC": {
        True: [
             "//vendor/oplus/kernel/dft/bazel:oplus_bsp_dft_olc",
        ],
    },
}

conditional_hdr_deps = {
    "CONFIG_OPLUS_CHG_TEST_KIT": {
        True: [
            ":test_kit_headers"
        ],
    },
    "CONFIG_OPLUS_DYNAMIC_CONFIG": {
        True: [
            ":oplus_cfg_headers"
        ],
    },
    "CONFIG_OPLUS_UFCS_CLASS": {
        True: [
            ":ufcs_class_headers"
        ],
    },
    "CONFIG_DISABLE_OPLUS_FUNCTION": {
        False: [
            "//vendor/oplus/kernel/touchpanel/kernelFwUpdate/bazel:oplus_bsp_fw_update_headers",
        ],
    },
    "CONFIG_OPLUS_OCPB": {
        True: [
                ":oplus_ocpb_headers",
        ],
    },
}

conditional_copt_deps = {
}

def define_oplus_chg_v2_module():
    oplus_chg_ic_prebuild("oplus_chg_v2")

    ddk_headers(
        name = "oplus_chg_v2_headers",
        hdrs  = native.glob([
            "v2/include/*.h",
            "v2/config/**/*"
        ]),
        includes = [
            "v2/include",
        ]
    )

    ddk_includes = [
        "v2",
        "v2/include",
        "v2/monitor",
        "v2/gauge_i2c_rst",
        "v2/ufcs/include",
        "v2/config",
        "v2/scripts",
        "v2/Makefile.json-build",
        "test-kit",
        "debug-kit",
        "config",
        "oplus_chg_v2_ic_cfg",
        "ocps",
    ]

    ddk_srcs = native.glob([
        "v2/**/*.h",
        "v2/oplus_chg_core.c",
        "v2/oplus_battery_log.c",
        "v2/oplus_chg_gki.c",
        "v2/oplus_chg_voter.c",
        "v2/oplus_chg_wired.c",
        "v2/oplus_chg_comm.c",
        "v2/oplus_chg_comm_replenish_bridge.c",
        "v2/oplus_chg_smart_replenish.c",
        "v2/oplus_chg_plc.c",
        "v2/oplus_chg_vooc.c",
        "v2/oplus_configfs.c",
        "v2/oplus_chg_dual_chan.c",
        "v2/oplus_chg_cpa.c",
        "v2/oplus_impedance_check.c",
        "v2/oplus_chg_ufcs.c",
        "v2/oplus_chg_ufcs_powerbank.c",
        "v2/oplus_chg_wls.c",
        "v2/oplus_chg_wls_powerbank.c",
        "v2/oplus_smart_chg.c",
        "v2/oplus_chg_pps.c",
        "v2/oplus_batt_bal.c",
        "v2/oplus_chg_mutual.c",
        "v2/oplus_reverse_chg.c",
        "v2/oplus_reverse_usb_enum.c",
        "v2/gauge_ic/oplus_hal_bq27541.c",
        "v2/hal/oplus_chg_ic.c",
        "v2/hal/oplus_virtual_buck.c",
        "v2/hal/oplus_virtual_asic.c",
        "v2/hal/oplus_virtual_gauge.c",
        "v2/hal/oplus_virtual_voocphy.c",
        "v2/hal/oplus_virtual_cp.c",
        "v2/hal/oplus_virtual_rx.c",
        "v2/hal/oplus_hal_wls.c",
        "v2/hal/oplus_hal_vooc.c",
        "v2/hal/oplus_virtual_dpdm_switch.c",
        "v2/hal/oplus_virtual_pps.c",
        "v2/hal/oplus_virtual_ufcs.c",
        "v2/hal/oplus_virtual_platufcs.c",
        "v2/hal/oplus_virtual_batt_bal.c",
        "v2/hal/oplus_virtual_level_shift.c",
        "v2/hal/oplus_virtual_reverse_chg.c",
        "v2/hal/oplus_virtual_boost.c",
        "v2/mms/oplus_mms.c",
        "v2/mms/oplus_msg_filter.c",
        "v2/mms/oplus_mms_gauge.c",
        "v2/mms/oplus_mms_wired.c",
        "v2/mms/gauge/oplus_sili.c",
        "v2/mms/gauge/oplus_chg_dual_cells_protection.c",
        "v2/mms/sec/oplus_sec.c",
        "v2/strategy/oplus_strategy.c",
        "v2/strategy/oplus_strategy_cgcl.c",
        "v2/strategy/oplus_strategy_inr_switch.c",
        "v2/strategy/oplus_strategy_pps_ufcs_curve.c",
        "v2/strategy/oplus_strategy_low_curr_full.c",
        "v2/strategy/oplus_strategy_pps_ufcs_curve_v2.c",
        "v2/strategy/oplus_strategy_cycle_current_derating.c",
        "v2/strategy/oplus_strategy_cycle_tier_derating.c",
        "v2/curve_algo/oplus_chg_ai_cv.c",
        "v2/strategy/oplus_strategy_ddrc.c",
        "v2/strategy/oplus_strategy_ddrc_v2.c",
        "v2/strategy/oplus_strategy_battery_smooth.c",
        "v2/strategy/oplus_strategy_volt_fastchg_allow.c",
        "v2/strategy/oplus_strategy_pcc.c",
        "v2/strategy/oplus_strategy_pcc_v2.c",
        "v2/monitor/oplus_monitor_core.c",
        "v2/monitor/oplus_chg_track.c",
        "v2/monitor/oplus_chg_ocps_err.c",
        "v2/monitor/oplus_chg_exception.c",
        "v2/plat_ufcs/plat_ufcs_notify.c",
        "v2/oplus_dischg_boost.c",
        "v2/oplus_gamepad.c"
    ]) + [
        ":oplus_chg_v2_ic_cfg"
    ]

    ddk_conditional_srcs = {
        "CONFIG_OPLUS_CHG_PARALLEL": {
            True: [
                "v2/oplus_parallel.c",
                "v2/hal/oplus_virtual_switching.c",
            ],
        },
        "CONFIG_OPLUS_CHG_SC7613_SWITCH": {
            True: [
                "v2/switching_ic/oplus_sc7613_switch.c"
            ],
        },
        "CONFIG_OPLUS_GAUGE_MPC7022": {
            True: [
                "v2/gauge_ic/oplus_gauge_reg_config.c",
                "v2/gauge_ic/oplus_gauge_reg_map.c",
                "v2/gauge_ic/mpc7022/mpc7022_reg_tables.c",
                "v2/gauge_ic/oplus_hal_mpc7022.c"
            ],
        },
        "CONFIG_OPLUS_GAUGE_SH366002": {
            True: [
                "v2/gauge_ic/oplus_hal_sh366002.c"
            ],
        },
        "CONFIG_OPLUS_GAUGE_NFG8011B": {
            True: [
                "v2/gauge_ic/oplus_hal_nfg8011b.c"
            ],
        },
        "CONFIG_OPLUS_GAUGE_BQ28Z610_RA": {
            True: [
                "v2/gauge_ic/oplus_hal_bq28z610.c"
            ],
        },
        "CONFIG_OPLUS_GAUGE_FUEL": {
            True: [
                "v2/gauge_ic/oplus_hal_fuel_gauge.c"
            ],
        },
        "CONFIG_OPLUS_CHG_IC_DEBUG": {
            True: [
                "v2/hal/debug/oplus_chg_ic_debug.c"
            ],
        },
        "CONFIG_OPLUS_STATE_RETENTION": {
            True: [
                "v2/oplus_chg_quirks.c",
                "v2/oplus_chg_state_retention.c"
            ],
        },
        "CONFIG_OPLUS_DA9313_CHARGER": {
            True: [
                "v2/charger_ic/oplus_da9313.c"
            ],
        },
        "CONFIG_OPLUS_ADSP_CHARGER": {
            True: [
                "v2/charger_ic/oplus_hal_adsp.c"
            ],
        },
        "CONFIG_OPLUS_MP2762_CHARGER": {
            True: [
                "v2/charger_ic/oplus_hal_mp2650.c"
            ],
        },
        "CONFIG_OPLUS_SGM41512_CHARGER": {
            True: [
                "v2/charger_ic/oplus_hal_sgm41512.c"
            ],
        },
        "CONFIG_OPLUS_HL7603_CHARGER": {
            True: [
                "v2/charger_ic/oplus_hal_hl7603.c"
            ],
        },
        "CONFIG_OPLUS_SY6603_BATT_BAL": {
            True: [
                "v2/batt_bal_ic/oplus_hal_sy6603.c"
            ],
        },
        "CONFIG_OPLUS_SC7637_LEVEL_SHIFT": {
            True: [
                "v2/level_shift_ic/oplus_hal_sc7637.c"
            ],
        },
        "CONFIG_OPLUS_CHG_AP_VOOCPHY": {
            True: [
                "v2/voocphy/oplus_ap_voocphy.c"
            ],
        },
        "CONFIG_OPLUS_CHG_ADSP_VOOCPHY": {
            True: [
                "v2/voocphy/oplus_adsp_voocphy.c"
            ],
        },
        "CONFIG_OPLUS_CHG_VOOCPHY_CHGLIB": {
            True: [
                "v2/voocphy/chglib/oplus_chglib.c"
            ],
        },
        "CONFIG_OPLUS_VOOCPHY_SC8517": {
            True: [
                "v2/voocphy/phy/oplus_sc8517.c"
            ],
        },
        "CONFIG_OPLUS_VOOCPHY_SC8527": {
            True: [
                "v2/voocphy/phy/oplus_sc8527.c"
            ],
        },
        "CONFIG_OPLUS_VOOCPHY_MAX77939": {
            True: [
                "v2/voocphy/phy/oplus_max77939.c"
            ],
        },
        "CONFIG_OPLUS_VOOCPHY_HL7138": {
            True: [
                "v2/voocphy/phy/oplus_hl7138.c"
            ],
        },
        "CONFIG_OPLUS_VOOCPHY_SLAVE_HL7138": {
            True: [
                "v2/voocphy/phy/oplus_hl7138_slave.c"
            ],
        },
        "CONFIG_OPLUS_VOOCPHY_SC8547A": {
            True: [
                "v2/voocphy/phy/oplus_sc8547a.c"
            ],
        },
        "CONFIG_OPLUS_CHG_MOS_CTRL": {
            True: [
                "v2/switching_ic/oplus_mos_ctrl.c"
            ],
        },
        "CONFIG_OPLUS_PHY_SC8547D": {
            True: [
                "v2/ufcs_ic/oplus_hal_sc8547d.c"
            ],
        },
        "CONFIG_OPLUS_WIRELESS_NU1619": {
            True: [
                "v2/wireless_ic/oplus_hal_nu1619.c"
            ],
        },
        "CONFIG_OPLUS_WIRELESS_NU1669": {
            True: [
                "v2/wireless_ic/oplus_hal_nu1669.c"
            ],
        },
        "CONFIG_OPLUS_WIRELESS_P9415": {
            True: [
                "v2/wireless_ic/oplus_hal_p9415.c"
            ],
        },
        "CONFIG_OPLUS_WIRELESS_SC96257": {
            True: [
                "v2/wireless_ic/oplus_hal_sc96257.c"
            ],
        },
        "CONFIG_OPLUS_CHARGEPUMP_HL7227": {
            True: [
                "v2/chargepump_ic/oplus_hal_hl7227.c"
            ],
        },
        "CONFIG_OPLUS_BOOST_SC83107": {
            True: [
                "v2/boost_ic/oplus_sc83107.c",
                "v2/boost_ic/oplus_sc83107_bcl.c"
            ],
        },
        "CONFIG_OPLUS_CHARGER_MAXIM": {
            True: [
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/1wire_protocol.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/bignum.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/deep_cover_coproc_sw.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/ds28e30.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/ecc_generate_key.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/ecdsa_generic_api.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/ecdsa_high.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/sha256_stone.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/ucl_rng.c",
                "v2/gauge_ic/oplus_maxim/oplus_ds28e30/ucl_sha256.c",
                "v2/gauge_ic/oplus_maxim/oplus_maxim.c"
            ],
        },
        "CONFIG_OPLUS_CHG_RECOVERY": {
            True: [
                "v2/recovery/oplus_chg_recovery.c",
            ],
        },
        "CONFIG_OPLUS_CHG_STATE_KEEP": {
            True: [
                "v2/recovery/state_keep/state_keep.c",
                "v2/recovery/state_keep/detection/wired_disconnect_detection.c",
                "v2/recovery/state_keep/detection/vooc_disconnect_detection.c",
                "v2/monitor/track/oplus_track_state_keep.c",
            ],
        },
        "CONFIG_OPLUS_DEBUG_AUTH": {
            True: [
                "v2/debug/oplus_debug_auth.c",
            ],
        },
    }

    ddk_copts = [
        "-Werror=parentheses",
        "-Werror=implicit-fallthrough",
        "-Werror=format",
        "-Wno-error=missing-prototypes"
    ]

    mutable_conditional_ko_deps = dict(conditional_ko_deps)

    return define_oplus_chg_modules(
        name = "oplus_chg_v2",
        out = "oplus_chg_v2.ko",
        srcs = ddk_srcs,
        conditional_srcs = ddk_conditional_srcs,
        includes = ddk_includes,
        ko_deps = [],
        local_defines = [
            "OPLUS_CHG_KO_BUILD",
            "OPLUS_FEATURE_CHG_BASIC",
        ],
        conditional_defines = {
            "qcom": ["CONFIG_OPLUS_FEATURE_OLC=1"],
        },
        copts = ddk_copts,
        conditional_ko_deps = mutable_conditional_ko_deps,
        conditional_hdr_deps = conditional_hdr_deps,
        conditional_copt_deps = conditional_copt_deps,
        module_config = "CONFIG_OPLUS_CHG_V2"
    )

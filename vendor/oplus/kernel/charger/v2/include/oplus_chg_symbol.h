#ifndef __OPLUS_CHG_SYMBOL_H__
#define __OPLUS_CHG_SYMBOL_H__

#ifdef OPLUS_CHG_KO_BUILD

#if __and(IS_MODULE(CONFIG_OPLUS_CHG), IS_MODULE(CONFIG_OPLUS_CHG_V2))

#include <linux/kconfig.h>

#if IS_ENABLED(CONFIG_OPLUS_SM8350_CHARGER) || IS_ENABLED(CONFIG_OPLUS_SM8450_CHARGER) || IS_ENABLED(CONFIG_OPLUS_SM8550_CHARGER)
#if IS_ENABLED(CONFIG_OPLUS_ADSP_CHARGER) || IS_ENABLED(CONFIG_OPLUS_ADSP_SM8450_CHARGER)
#define USE_ADSP
#endif
#endif

#ifdef USE_ADSP

#if IS_ENABLED(CONFIG_OPLUS_SM8350_CHARGER)
#define oplus_turn_off_power_when_adsp_crash oplus_turn_off_power_when_adsp_crash_v2
#endif
#define oplus_is_pd_svooc oplus_is_pd_svooc_v2
#if defined(CONFIG_OPLUS_SM8350_CHARGER)
#define oplus_adsp_crash_recover_work oplus_adsp_crash_recover_work_v2
#endif
#define qti_battery_charger_get_prop qti_battery_charger_get_prop_v2
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 6, 0))
#define qti_battery_charger_set_prop qti_battery_charger_set_prop_v2
#endif
#define register_hboost_event_notifier register_hboost_event_notifier_v2
#define unregister_hboost_event_notifier unregister_hboost_event_notifier_v2
#endif /* USE_ADSP */

#if IS_ENABLED(CONFIG_OPLUS_AUDIO_SWITCH_GLINK)
#define register_chg_glink_notifier register_chg_glink_notifier_v2
#define unregister_chg_glink_notifier unregister_chg_glink_notifier_v2
#endif

#if IS_ENABLED(CONFIG_OPLUS_SM6115R_CHARGER)
#define oplus_chg_set_camera_on oplus_chg_set_camera_on_v2
#endif

#endif /* CONFIG_OPLUS_CHG & CONFIG_OPLUS_CHG_V2 */
#endif /* OPLUS_CHG_KO_BUILD */

#endif /* __OPLUS_CHG_SYMBOL_H__ */

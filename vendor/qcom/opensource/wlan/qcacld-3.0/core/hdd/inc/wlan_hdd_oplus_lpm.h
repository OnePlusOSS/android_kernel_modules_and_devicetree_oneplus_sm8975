/*
******************************************************************************
** Copyright (C), 2019-2029, Oplus Mobile Comm Corp., Ltd
** File: wlan_hdd_oplus_lpm.h
** Description: add for connectivity power monitor LPM uevent interface in HDD
** Version: 1.0
** Date : 2026/04/23
** CONNECTIVITY.WIFI.HARDWARE.POWER
** TAG: OPLUS_FEATURE_CONN_POWER_MONITOR
** ------------------------------- Revision History: ----------------------------
** <author>     <data>   <version>
** ------------------------------------------------------------------------------
** LiFenfen   2026/04/23    1.0
******************************************************************************
*/
#ifndef WLAN_HDD_OPLUS_LPM_H
#define WLAN_HDD_OPLUS_LPM_H

#ifdef OPLUS_FEATURE_CONN_POWER_MONITOR
/*
 * OPLUS LPM uevent: defined in wma (e.g. wma_features.c). HDD must not
 * #include wma_internal.h for the symbol: that header also defines
 * struct index_data_rate_type / index_vht_data_rate_type and conflicts
 * with wlan_hdd_stats.h. Include this header only under the same #ifdef
 * in .c files.
 */
int oplusLpmSendUevent(const char *src);
#endif /* OPLUS_FEATURE_CONN_POWER_MONITOR */

#endif /* WLAN_HDD_OPLUS_LPM_H */

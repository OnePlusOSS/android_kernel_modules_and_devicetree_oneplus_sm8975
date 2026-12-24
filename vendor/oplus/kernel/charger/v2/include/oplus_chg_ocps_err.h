/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _OPLUS_CHG_OCPS_ERR_H_
#define _OPLUS_CHG_OCPS_ERR_H_

#if IS_ENABLED(CONFIG_OPLUS_OCPB)
int oplus_chg_ocps_err_init(void);
void oplus_chg_ocps_err_exit(void);
#else
static inline int oplus_chg_ocps_err_init(void)
{
	return 0;
}
static inline void oplus_chg_ocps_err_exit(void)
{
}
#endif

#endif /* _OPLUS_CHG_OCPS_ERR_H_ */

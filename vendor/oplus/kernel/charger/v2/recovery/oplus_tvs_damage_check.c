#define pr_fmt(fmt) "[TVS_DAMAGE_CHECK]([%s][%d]): " fmt, __func__, __LINE__

#include <linux/device.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/workqueue.h>

#include <oplus_chg_ic.h>
#include <oplus_chg_mutual.h>
#include <oplus_chg_module.h>
#include <oplus_mms.h>
#if IS_ENABLED(CONFIG_TCPC_CLASS)
#include <tcpm.h>
#endif

#include <oplus_tvs_damage_check.h>


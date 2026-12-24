/***************************************************************
** Copyright (C), 2024, OPLUS Mobile Comm Corp., Ltd
**
** File : oplus_display_sysfs_attrs.h
** Description : oplus display private api implement
** Version : 1.0
** Date : 2024/05/09
** Author : Display
******************************************************************/
#ifndef _OPLUS_DISPLAY_SYSFS_ATTRS_H_
#define _OPLUS_DISPLAY_SYSFS_ATTRS_H_

#include <linux/err.h>
#include <linux/list.h>
#include <linux/of.h>
#include "msm_drv.h"
#include "sde_connector.h"
#include "sde_crtc.h"
#include "sde_hw_dspp.h"
#include "sde_plane.h"
#include "msm_mmu.h"
#include "dsi_display.h"
#include "dsi_panel.h"
#include "dsi_ctrl.h"
#include "dsi_ctrl_hw.h"
#include "dsi_drm.h"
#include "dsi_clk.h"
#include "dsi_pwr.h"
#include "sde_dbg.h"
#include <linux/kobject.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/module.h>
#include <linux/init.h>
#include <drm/drm_mipi_dsi.h>
#include "oplus_display_utils.h"
#include "oplus_display_dfte.h"

#define DISPLAY_TOOL_CMD_KEYWORD "[display:sh]"

extern u32 oplus_last_backlight;
extern unsigned int oplus_display_trace_enable;

int oplus_display_set_vendor(struct dsi_display *display);
int oplus_display_panel_update_spr_mode(void);
int oplus_interpolate(int x, int xa, int xb, int ya, int yb);
int oplus_display_get_panel_btbsn_sub(struct dsi_display *display, char *btbsn_buf);
int oplus_display_private_api_init(void);
void oplus_display_private_api_exit(void);

#endif /* _OPLUS_DISPLAY_SYSFS_ATTRS_H_ */

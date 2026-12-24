/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _OCPB_DEBUGFS_H_
#define _OCPB_DEBUGFS_H_

#include <linux/types.h>
#include "ocpb_format.h"

enum ocpb_param_source {
	OCPB_PARAM_SRC_NONE = 0,
	OCPB_PARAM_SRC_OCPB,
	OCPB_PARAM_SRC_DTS,
	OCPB_PARAM_SRC_ERROR,
};

int ocpb_debugfs_init(void);
void ocpb_debugfs_exit(void);
int ocpb_debugfs_register_feature(const char *feature_path);
void ocpb_debugfs_unregister_feature(const char *feature_path);
void ocpb_debugfs_feature_apply_result(const char *feature_path, int err);
void ocpb_debugfs_set_staging_version(const char *ver);
void ocpb_debugfs_set_param_source(const char *feature_path,
				   enum ocpb_param_source src);
void ocpb_debugfs_set_candidates(struct ocpb_manifest_candidate *candidates,
				 u32 count, const char *selected_name);

#endif /* _OCPB_DEBUGFS_H_ */

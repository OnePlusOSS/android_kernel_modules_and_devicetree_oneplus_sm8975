/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _OPLUS_KGSL_GAMEOPT_INTERNAL_H_
#define _OPLUS_KGSL_GAMEOPT_INTERNAL_H_

#include <linux/oplus_kgsl_gameopt.h>

struct kgsl_context;
struct kgsl_drawobj;
struct retire_info;
struct submission_info;

void oplus_kgsl_gameopt_queued(struct kgsl_drawobj *drawobj);
void oplus_kgsl_gameopt_ready(struct kgsl_drawobj *drawobj, u32 requeue_count);
void oplus_kgsl_gameopt_submitted(struct kgsl_drawobj *drawobj,
	const struct submission_info *info);
void oplus_kgsl_gameopt_retired(struct kgsl_context *context,
	const struct retire_info *info, u32 flags);

#endif /* _OPLUS_KGSL_GAMEOPT_INTERNAL_H_ */

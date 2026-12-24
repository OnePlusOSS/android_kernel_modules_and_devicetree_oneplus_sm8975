/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * ocpb_pblb.h — PBLB visitor interface (Parameter Block Layout Binary)
 *
 * Wire structures live in ocpb_format.h.  External callers use oplus_ocpb.h.
 */
#ifndef _OCPB_PBLB_H_
#define _OCPB_PBLB_H_

#include <linux/types.h>

#include "ocpb_format.h"

/**
 * struct ocpb_pblb_visitor — optional callbacks while parsing a PBLB blob
 *
 * Any pointer may be NULL; missing callbacks are skipped except structural
 * validation still runs.
 */
struct ocpb_pblb_visitor {
	/**
	 * on_field - scalar or array field
	 * @name: field name from PBLB string pool (NULL for top-level scalar arrays)
	 * Return 0 to continue, non-zero to abort (propagated out of ocpb_pblb_parse).
	 */
	int (*on_field)(void *ctx, const char *name, u8 type,
			const u8 *data, u32 count, u32 elem_size);

	int (*on_blob_start)(void *ctx, const char *name, u32 blob_size);
	int (*on_blob_end)(void *ctx, const char *name);
};

/**
 * ocpb_pblb_elem_size - wire width for PBLB field @type (PBLB_TYPE_* per C.4)
 *
 * Not for ocpb_param_entry.type (OCPB_TYPE_*).  Returns -1 for STR/BLOB/unknown.
 */
int ocpb_pblb_elem_size(u8 type);

/** Human-readable PBLB field type (C.4); "unknown" if invalid. */
const char *ocpb_pblb_scalar_type_name(u8 type);

#endif /* _OCPB_PBLB_H_ */

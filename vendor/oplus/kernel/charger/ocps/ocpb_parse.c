// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_parse.c — OCPB binary validation, parsing, and staging-index build
 *
 * Implements ocpb_parse_into_staging() which:
 *   1. Validates the 64-byte header (magic, format version, sizes, offsets).
 *   2. Checks Module / Param / Feature table boundaries with overflow guards.
 *   3. Validates the String Pool region and all name_offset / ext references.
 *   4. Enforces PARAM_FLAG_INLINE / PARAM_FLAG_TAIL_IS_EXT mutual-exclusivity
 *      and the format-1.1 tail decoding rules (OCPS-02, OCPS-03).
 *   5. Calls ocpb_apply_pifo_gate() for D-16 device-identity enforcement.
 *   6. Builds a sorted-array param index (by sort_key = module_id<<16|param_id)
 *      into a newly allocated struct oplus_ocpb_param_set (OCPS-07).
 *
 * Index strategy: sorted array + binary search — locked by 01-03.
 */

#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/sort.h>
#include <linux/overflow.h>
#include <linux/string.h>

#include "oplus_ocpb.h"
#include "ocpb_format.h"
#include "ocpb_index.h"
#include "ocpb_pblb.h"

/* -----------------------------------------------------------------------
 * Internal helpers
 * ----------------------------------------------------------------------- */

/**
 * pool_str_ok() - check that a name_offset is a valid NUL-terminated string
 *                 position within the string pool
 * @pool:      pointer to the beginning of the string pool in the firmware
 * @pool_size: byte size of the pool
 * @offset:    the name_offset value to validate
 *
 * Returns true if buf[pool_base + offset] is within bounds and the string
 * contains at least one NUL byte within the pool.
 */
static bool pool_str_ok(const u8 *pool, u32 pool_size, u32 offset)
{
	const u8 *p;
	u32 remaining;

	if (offset >= pool_size)
		return false;

	p = pool + offset;
	remaining = pool_size - offset;

	/* Scan for NUL within the pool boundary. */
	return memchr(p, 0, remaining) != NULL;
}

/**
 * pool_range_ok() - check that [offset, offset+size) lies within the pool
 */
static bool pool_range_ok(u32 pool_size, u32 offset, u32 size)
{
	u32 end;

	if (size == 0)
		return true; /* empty range is always valid */
	if (check_add_overflow(offset, size, &end))
		return false;
	return end <= pool_size;
}

static const char *ocpb_pool_cstr(const u8 *pool, u32 pool_size, u32 off)
{
	if (!pool || !pool_str_ok(pool, pool_size, off))
		return NULL;
	return (const char *)(pool + off);
}

static const char *ocpb_lookup_module_name(const u8 *buf, u32 mod_off, u32 mod_count,
					   const u8 *pool, u32 pool_size, u16 module_id)
{
	const struct ocpb_module_entry *me;
	u32 i;

	if (!mod_count)
		return NULL;

	me = (const struct ocpb_module_entry *)(buf + mod_off);
	for (i = 0; i < mod_count; i++) {
		if (le16_to_cpu(me[i].module_id) == module_id)
			return ocpb_pool_cstr(pool, pool_size,
					      le32_to_cpu(me[i].name_offset));
	}
	return NULL;
}

static const char *ocpb_lookup_feature_name(const u8 *buf, u32 feat_off, u32 feat_count,
					    const u8 *pool, u32 pool_size,
					    u16 module_id, u16 feature_id)
{
	const struct ocpb_feature_entry *fe;
	u32 i;

	if (!feat_count)
		return NULL;

	fe = (const struct ocpb_feature_entry *)(buf + feat_off);
	for (i = 0; i < feat_count; i++) {
		if (le16_to_cpu(fe[i].module_id) == module_id &&
		    le16_to_cpu(fe[i].feature_id) == feature_id)
			return ocpb_pool_cstr(pool, pool_size,
					      le32_to_cpu(fe[i].name_offset));
	}
	return NULL;
}

static int ocpb_append_pool_string(struct oplus_ocpb_param_set *ps, const char *str,
				   u32 *out_off)
{
	size_t len;
	u8 *np;
	u32 new_sz;

	if (!str || !*str)
		return -EINVAL;

	len = strlen(str) + 1;
	if (check_add_overflow((size_t)ps->string_pool_size, len, &new_sz))
		return -EINVAL;

	np = krealloc(ps->string_pool, new_sz, GFP_KERNEL);
	if (!np)
		return -ENOMEM;

	memmove(np + ps->string_pool_size, str, len);
	*out_off = ps->string_pool_size;
	ps->string_pool = np;
	ps->string_pool_size = new_sz;
	return 0;
}

static int ocpb_param_record_set_symbolic_path(struct oplus_ocpb_param_set *ps,
					       const u8 *buf, u32 mod_off, u32 mod_count,
					       u32 feat_off, u32 feat_count,
					       u32 base_pool_size,
					       const struct ocpb_param_entry *pe,
					       struct ocpb_param_record *rec)
{
	const char *mod, *feat, *param;
	char path[OCPB_MAX_PATH + 1];
	u32 path_off;
	int n;
	u16 mid = le16_to_cpu(pe->module_id);
	u16 fid = le16_to_cpu(pe->feature_id);

	mod = ocpb_lookup_module_name(buf, mod_off, mod_count, ps->string_pool,
				      base_pool_size, mid);
	feat = ocpb_lookup_feature_name(buf, feat_off, feat_count, ps->string_pool,
					base_pool_size, mid, fid);
	param = ocpb_pool_cstr(ps->string_pool, base_pool_size,
			       le32_to_cpu(pe->name_offset));
	if (!mod || !feat || !param)
		return 0;

	n = snprintf(path, sizeof(path), "%s.%s.%s", mod, feat, param);
	if (n < 0 || n >= (int)sizeof(path))
		return -EINVAL;

	if (ocpb_append_pool_string(ps, path, &path_off))
		return -ENOMEM;

	rec->name_offset = path_off;
	return 0;
}

/**
 * param_sort_cmp() - comparison function for sort() on ocpb_param_record
 */
static int param_sort_cmp(const void *a, const void *b)
{
	const struct ocpb_param_record *ra = a;
	const struct ocpb_param_record *rb = b;

	if (ra->sort_key < rb->sort_key)
		return -1;
	if (ra->sort_key > rb->sort_key)
		return 1;
	return 0;
}

/* -----------------------------------------------------------------------
 * Table geometry descriptor for decomposed validation
 * ----------------------------------------------------------------------- */

struct ocpb_table_geometry {
	u32 total_size;
	u32 mod_count, feat_count, param_count;
	u32 mod_off, param_off, feat_off;
	u32 pool_off, pool_size;
	u32 sig_off, sig_size;
	size_t mod_sz, param_sz, feat_sz;
};

/* -----------------------------------------------------------------------
 * Header and table validation helpers
 * ----------------------------------------------------------------------- */

static void ocpb_extract_geometry(const struct ocpb_header *hdr,
				  struct ocpb_table_geometry *geo)
{
	geo->sig_off    = le32_to_cpu(hdr->sig_offset);
	geo->sig_size   = le32_to_cpu(hdr->sig_size);
	geo->mod_count   = le16_to_cpu(hdr->module_count);
	geo->feat_count  = le16_to_cpu(hdr->feature_count);
	geo->param_count = le32_to_cpu(hdr->param_count);
	geo->mod_off     = le32_to_cpu(hdr->module_table_offset);
	geo->param_off   = le32_to_cpu(hdr->param_table_offset);
	geo->feat_off    = le32_to_cpu(hdr->feature_table_offset);
	geo->pool_off    = le32_to_cpu(hdr->string_pool_offset);
	geo->pool_size   = le32_to_cpu(hdr->string_pool_size);
}

static int ocpb_validate_header(const u8 *buf, size_t len,
				const struct ocpb_header **out_hdr,
				struct ocpb_table_geometry *geo)
{
	const struct ocpb_header *hdr;

	if (!buf || len < OCPB_HEADER_SIZE) {
		pr_err("oplus_ocpb: buffer too small (%zu bytes)\n", len);
		return -EINVAL;
	}

	hdr = (const struct ocpb_header *)buf;

	if (le32_to_cpu(hdr->magic) != OCPB_MAGIC_LE) {
		pr_err("oplus_ocpb: bad magic 0x%08x (expected 0x%08x)\n",
		       le32_to_cpu(hdr->magic), OCPB_MAGIC_LE);
		return -EPROTO;
	}

	if (le16_to_cpu(hdr->format_version_major) != OCPB_FMT_MAJOR) {
		pr_err("oplus_ocpb: unsupported format_version_major %u\n",
		       le16_to_cpu(hdr->format_version_major));
		return -EPROTO;
	}

	if (le32_to_cpu(hdr->header_size) != OCPB_HEADER_SIZE) {
		pr_err("oplus_ocpb: unexpected header_size %u\n",
		       le32_to_cpu(hdr->header_size));
		return -EINVAL;
	}

	geo->total_size = le32_to_cpu(hdr->total_size);
	if ((size_t)geo->total_size != len) {
		pr_err("oplus_ocpb: total_size %u != buffer %zu\n",
		       geo->total_size, len);
		return -EINVAL;
	}

	ocpb_extract_geometry(hdr, geo);

	if (hdr->sig_algorithm == OCPB_SIG_ALGO_NONE &&
	    (geo->sig_off != 0 || geo->sig_size != 0)) {
		pr_err("oplus_ocpb: sig_algo=0 but sig_offset=%u sig_size=%u\n",
		       geo->sig_off, geo->sig_size);
		return -EINVAL;
	}

	*out_hdr = hdr;
	return 0;
}

static int ocpb_check_table_in_bounds(const char *name, const char *ovfl_msg,
				      u32 count, size_t entry_sz, u32 off,
				      u32 total_size, size_t *out_sz)
{
	if (check_mul_overflow((size_t)count, entry_sz, out_sz)) {
		pr_err("oplus_ocpb: %s\n", ovfl_msg);
		return -EINVAL;
	}
	if (count > 0 &&
	    (off < OCPB_HEADER_SIZE ||
	     (u64)off + *out_sz > total_size)) {
		pr_err("oplus_ocpb: %s out of bounds (off=%u sz=%zu total=%u)\n",
		       name, off, *out_sz, total_size);
		return -EINVAL;
	}
	return 0;
}

static int ocpb_validate_table_regions(struct ocpb_table_geometry *geo)
{
	int ret;

	ret = ocpb_check_table_in_bounds("module table", "module table size overflow",
					 geo->mod_count, sizeof(struct ocpb_module_entry),
					 geo->mod_off, geo->total_size, &geo->mod_sz);
	if (ret)
		return ret;

	ret = ocpb_check_table_in_bounds("param table", "param table size overflow",
					 geo->param_count, sizeof(struct ocpb_param_entry),
					 geo->param_off, geo->total_size, &geo->param_sz);
	if (ret)
		return ret;

	ret = ocpb_check_table_in_bounds("feature table", "feature table size overflow",
					 geo->feat_count, sizeof(struct ocpb_feature_entry),
					 geo->feat_off, geo->total_size, &geo->feat_sz);
	if (ret)
		return ret;

	if (geo->pool_size > 0 &&
	    (geo->pool_off < OCPB_HEADER_SIZE ||
	     (u64)geo->pool_off + geo->pool_size > geo->total_size)) {
		pr_err("oplus_ocpb: string pool out of bounds (off=%u sz=%u total=%u)\n",
		       geo->pool_off, geo->pool_size, geo->total_size);
		return -EINVAL;
	}

	return 0;
}

static bool ocpb_regions_overlap(u32 off1, u64 sz1, u32 off2, u64 sz2)
{
	u64 end1 = (u64)off1 + sz1;
	u64 end2 = (u64)off2 + sz2;

	return off1 < end2 && end1 > off2;
}

static int ocpb_check_table_overlaps(const struct ocpb_table_geometry *geo)
{
	if (geo->param_count > 0 && geo->mod_count > 0 &&
	    ocpb_regions_overlap(geo->param_off, geo->param_sz,
				 geo->mod_off, geo->mod_sz)) {
		pr_err("oplus_ocpb: param table overlaps module table\n");
		return -EINVAL;
	}
	if (geo->param_count > 0 && geo->feat_count > 0 &&
	    ocpb_regions_overlap(geo->param_off, geo->param_sz,
				 geo->feat_off, geo->feat_sz)) {
		pr_err("oplus_ocpb: param table overlaps feature table\n");
		return -EINVAL;
	}
	if (geo->param_count > 0 && geo->pool_size > 0 &&
	    ocpb_regions_overlap(geo->param_off, geo->param_sz,
				 geo->pool_off, geo->pool_size)) {
		pr_err("oplus_ocpb: param table overlaps string pool\n");
		return -EINVAL;
	}
	return 0;
}

static int ocpb_validate_table_bounds(struct ocpb_table_geometry *geo)
{
	int ret;

	ret = ocpb_validate_table_regions(geo);
	if (ret)
		return ret;

	return ocpb_check_table_overlaps(geo);
}

static int ocpb_verify_signature(const u8 *buf, const struct ocpb_header *hdr,
				 const struct ocpb_table_geometry *geo)
{
	int ret;

	if (hdr->sig_algorithm == OCPB_SIG_ALGO_ED25519) {
		pr_err("oplus_ocpb: Ed25519 OCPB is not supported in this kernel — use RSA PKCS#1 v1.5 + SHA-256 (sig_algorithm=0x02) or re-sign the image\n");
		return -EPROTO;
	}
	if (hdr->sig_algorithm == OCPB_SIG_ALGO_RSA_PKCS1_SHA256) {
		if (geo->sig_off == 0 || geo->sig_size == 0) {
			pr_err("oplus_ocpb: sig_algorithm=RSA but sig_offset=%u sig_size=%u\n",
			       geo->sig_off, geo->sig_size);
			return -EINVAL;
		}
		if ((u64)geo->sig_off + geo->sig_size > geo->total_size) {
			pr_err("oplus_ocpb: signature region [%u+%u) exceeds total_size=%u\n",
			       geo->sig_off, geo->sig_size, geo->total_size);
			return -EINVAL;
		}
		ret = ocpb_verify_rsa_pkcs1_sha256(buf, geo->sig_off, geo->sig_size);
		if (ret) {
			pr_err("oplus_ocpb: RSA verification failed (%d); base candidate rejected\n",
			       ret);
			return ret;
		}
		pr_info("oplus_ocpb: RSA PKCS#1 + SHA-256 verification passed\n");
	} else if (hdr->sig_algorithm != OCPB_SIG_ALGO_NONE) {
		pr_err("oplus_ocpb: unknown sig_algorithm 0x%02x\n",
		       hdr->sig_algorithm);
		return -EPROTO;
	}
	return 0;
}

/* -----------------------------------------------------------------------
 * Staging allocation helper
 * ----------------------------------------------------------------------- */

static int ocpb_alloc_staging(const u8 *buf, const struct ocpb_header *hdr,
			      const struct ocpb_table_geometry *geo,
			      struct oplus_ocpb_param_set **out_ps)
{
	struct oplus_ocpb_param_set *ps;

	ps = kzalloc(sizeof(*ps), GFP_KERNEL);
	if (!ps)
		return -ENOMEM;

	ps->format_version_minor = (u8)le16_to_cpu(hdr->format_version_minor);
	ps->file_version_major = le16_to_cpu(hdr->file_version_major);
	ps->file_version_minor = le16_to_cpu(hdr->file_version_minor);
	ps->file_type = hdr->file_type;
	ps->module_count  = (u16)geo->mod_count;
	ps->feature_count = (u16)geo->feat_count;
	ps->param_count   = geo->param_count;

	if (geo->pool_size > 0) {
		ps->string_pool = kmemdup(buf + geo->pool_off, geo->pool_size, GFP_KERNEL);
		if (!ps->string_pool) {
			kfree(ps);
			return -ENOMEM;
		}
		ps->string_pool_size = geo->pool_size;
	}

	*out_ps = ps;
	return 0;
}

/* -----------------------------------------------------------------------
 * Param entry decoding helpers
 * ----------------------------------------------------------------------- */

static int ocpb_decode_tail_ext(struct ocpb_param_record *rec,
				const struct ocpb_param_entry *pe,
				u32 idx, u32 pool_size)
{
	u32 ext_off = le32_to_cpu(*(const __le32 *)&pe->tail[0]);
	u32 ext_sz  = le32_to_cpu(*(const __le32 *)&pe->tail[4]);

	if (!pool_range_ok(pool_size, ext_off, ext_sz)) {
		pr_err("oplus_ocpb: param[%u] ext [%u+%u) outside pool (sz=%u)\n",
		       idx, ext_off, ext_sz, pool_size);
		return -EINVAL;
	}
	if (rec->data_size > ext_sz) {
		pr_err("oplus_ocpb: param[%u] TAIL_IS_EXT data_size %u > ext_size %u\n",
		       idx, rec->data_size, ext_sz);
		return -EINVAL;
	}
	rec->ext_offset = ext_off;
	rec->ext_size   = ext_sz;
	return 0;
}

static int ocpb_decode_tail_inline(struct ocpb_param_record *rec,
				   const struct ocpb_param_entry *pe,
				   u32 idx)
{
	u64 val = 0;
	u32 j;

	if (rec->data_size > sizeof(pe->tail)) {
		pr_err("oplus_ocpb: param[%u] INLINE data_size %u > 8\n",
		       idx, rec->data_size);
		return -EINVAL;
	}
	for (j = 0; j < rec->data_size; j++)
		val |= (u64)pe->tail[j] << (j * 8);
	rec->inline_val = val;
	return 0;
}

static int ocpb_decode_tail_legacy(struct ocpb_param_record *rec,
				   const struct ocpb_param_entry *pe,
				   u32 idx, u32 pool_size)
{
	u32 data_size = rec->data_size;

	switch (pe->type) {
	case 0: case 1: case 2: case 3:  /* uint8..uint64 */
	case 4: case 5: case 6: case 7:  /* int8..int64 */
	case 8:                          /* bool */
	{
		u64 val = 0;
		u32 sz = min_t(u32, data_size, (u32)sizeof(pe->tail));
		u32 j;

		for (j = 0; j < sz; j++)
			val |= (u64)pe->tail[j] << (j * 8);
		rec->inline_val = val;
		rec->flags |= PARAM_FLAG_INLINE;
		break;
	}
	default:
	{
		u32 ext_off = le32_to_cpu(*(const __le32 *)&pe->tail[0]);
		u32 ext_sz  = le32_to_cpu(*(const __le32 *)&pe->tail[4]);

		if (!pool_range_ok(pool_size, ext_off, ext_sz)) {
			pr_err("oplus_ocpb: param[%u] legacy ext [%u+%u) outside pool\n",
			       idx, ext_off, ext_sz);
			return -EINVAL;
		}
		if (data_size > ext_sz) {
			pr_err("oplus_ocpb: param[%u] legacy data_size %u > ext_size %u\n",
			       idx, data_size, ext_sz);
			return -EINVAL;
		}
		rec->ext_size   = ext_sz;
		rec->flags |= PARAM_FLAG_TAIL_IS_EXT;
		break;
	}
	}
	return 0;
}

static int ocpb_decode_param_entry(struct ocpb_param_record *rec,
				   const struct ocpb_param_entry *pe,
				   u32 idx, u32 pool_size,
				   const u8 *string_pool)
{
	u8  flags     = pe->flags;
	u32 data_size = le32_to_cpu(pe->data_size);
	u32 name_off  = le32_to_cpu(pe->name_offset);

	if ((flags & PARAM_FLAG_INLINE) &&
	    (flags & PARAM_FLAG_TAIL_IS_EXT)) {
		pr_err("oplus_ocpb: param[%u] has both INLINE and TAIL_IS_EXT\n", idx);
		return -EINVAL;
	}

	if (pool_size > 0 && !pool_str_ok(string_pool, pool_size, name_off)) {
		pr_err("oplus_ocpb: param[%u] name_offset %u invalid\n", idx, name_off);
		return -EINVAL;
	}

	rec->sort_key    = ((u32)le16_to_cpu(pe->module_id) << 16) |
			    (u32)le16_to_cpu(pe->param_id);
	rec->feature_id  = le16_to_cpu(pe->feature_id);
	rec->type        = pe->type;
	rec->flags       = flags;
	rec->name_offset = name_off;
	rec->data_size   = data_size;

	if (flags & PARAM_FLAG_TAIL_IS_EXT)
		return ocpb_decode_tail_ext(rec, pe, idx, pool_size);

	if (flags & PARAM_FLAG_INLINE)
		return ocpb_decode_tail_inline(rec, pe, idx);

	return ocpb_decode_tail_legacy(rec, pe, idx, pool_size);
}

static int ocpb_validate_param_post(struct oplus_ocpb_param_set *ps,
				    const struct ocpb_param_entry *pe,
				    struct ocpb_param_record *rec,
				    u32 idx,
				    const u8 *buf, u32 mod_off, u32 mod_count,
				    u32 feat_off, u32 feat_count, u32 pool_size)
{
	int ret;

	if (rec->type == OCPB_TYPE_PBLB) {
		if (!(rec->flags & PARAM_FLAG_TAIL_IS_EXT)) {
			pr_err("oplus_ocpb: param[%u] PBLB without pool ext region\n", idx);
			return -EINVAL;
		}
		ret = ocpb_pblb_parse(ps->string_pool + rec->ext_offset,
				      rec->ext_size, 0, NULL, NULL);
		if (ret) {
			pr_err("oplus_ocpb: param[%u] PBLB parse failed: %d\n", idx, ret);
			return ret;
		}
	}

	ret = ocpb_param_record_set_symbolic_path(ps, buf, mod_off, mod_count,
						  feat_off, feat_count,
						  pool_size, pe, rec);
	if (ret)
		pr_err("oplus_ocpb: param[%u] symbolic path failed: %d\n", idx, ret);

	return ret;
}

static int ocpb_parse_all_params(struct oplus_ocpb_param_set *ps,
				 const u8 *buf,
				 const struct ocpb_table_geometry *geo)
{
	u32 i;
	int ret;

	if (geo->param_count == 0)
		return 0;

	ps->params = kcalloc(geo->param_count, sizeof(*ps->params), GFP_KERNEL);
	if (!ps->params)
		return -ENOMEM;

	for (i = 0; i < geo->param_count; i++) {
		const struct ocpb_param_entry *pe =
			(const struct ocpb_param_entry *)(buf + geo->param_off) + i;

		ret = ocpb_decode_param_entry(&ps->params[i], pe, i,
					      geo->pool_size, ps->string_pool);
		if (ret)
			return ret;

		ret = ocpb_validate_param_post(ps, pe, &ps->params[i], i,
					       buf, geo->mod_off, geo->mod_count,
					       geo->feat_off, geo->feat_count,
					       geo->pool_size);
		if (ret)
			return ret;
	}

	sort(ps->params, geo->param_count, sizeof(*ps->params),
	     param_sort_cmp, NULL);
	return 0;
}

/* -----------------------------------------------------------------------
 * Module/Feature table metadata copy
 * ----------------------------------------------------------------------- */

static int ocpb_copy_module_metadata(struct oplus_ocpb_param_set *ps,
				     const u8 *buf, u32 mod_off, u32 mod_count)
{
	const struct ocpb_module_entry *wire_me =
		(const struct ocpb_module_entry *)(buf + mod_off);
	struct ocpb_native_module_entry *native_me;
	u32 i;

	native_me = kcalloc(mod_count, sizeof(*native_me), GFP_KERNEL);
	if (!native_me)
		return -ENOMEM;

	for (i = 0; i < mod_count; i++) {
		native_me[i].module_id =
			le16_to_cpu(wire_me[i].module_id);
		native_me[i].mod_version_major =
			wire_me[i].mod_version_major;
		native_me[i].mod_version_minor =
			wire_me[i].mod_version_minor;
		native_me[i].name_offset =
			le32_to_cpu(wire_me[i].name_offset);
		native_me[i].param_count =
			le16_to_cpu(wire_me[i].param_count);
		native_me[i].feature_count =
			le16_to_cpu(wire_me[i].feature_count);
		native_me[i].first_param_index =
			le32_to_cpu(wire_me[i].first_param_index);
		native_me[i].first_feature_index =
			le32_to_cpu(wire_me[i].first_feature_index);
		native_me[i].flags = wire_me[i].flags;
		memmove(native_me[i].reserved,
		       wire_me[i].reserved,
		       sizeof(native_me[i].reserved));
	}

	ps->module_entries = native_me;
	ps->module_entries_count = mod_count;
	return 0;
}

static int ocpb_copy_feature_metadata(struct oplus_ocpb_param_set *ps,
				      const u8 *buf, u32 feat_off, u32 feat_count)
{
	const struct ocpb_feature_entry *wire_fe =
		(const struct ocpb_feature_entry *)(buf + feat_off);
	struct ocpb_native_feature_entry *native_fe;
	u32 i;

	native_fe = kcalloc(feat_count, sizeof(*native_fe), GFP_KERNEL);
	if (!native_fe)
		return -ENOMEM;

	for (i = 0; i < feat_count; i++) {
		native_fe[i].feature_id =
			le16_to_cpu(wire_fe[i].feature_id);
		native_fe[i].module_id =
			le16_to_cpu(wire_fe[i].module_id);
		native_fe[i].name_offset =
			le32_to_cpu(wire_fe[i].name_offset);
		native_fe[i].enabled = wire_fe[i].enabled;
		memmove(native_fe[i].padding,
		       wire_fe[i].padding,
		       sizeof(native_fe[i].padding));
	}

	ps->feature_entries = native_fe;
	ps->feature_entries_count = feat_count;
	return 0;
}

static int ocpb_copy_table_metadata(struct oplus_ocpb_param_set *ps,
				    const u8 *buf,
				    const struct ocpb_table_geometry *geo)
{
	int ret;

	if (geo->mod_count > 0) {
		ret = ocpb_copy_module_metadata(ps, buf, geo->mod_off, geo->mod_count);
		if (ret)
			return ret;
	}

	if (geo->feat_count > 0) {
		ret = ocpb_copy_feature_metadata(ps, buf, geo->feat_off, geo->feat_count);
		if (ret)
			return ret;
	}

	return 0;
}

/* -----------------------------------------------------------------------
 * Public interface
 * ----------------------------------------------------------------------- */

/**
 * oplus_ocpb_param_set_free() - release core memory in a param set
 * @ps: param set to free (NULL is a no-op)
 *
 * Frees module_entries, feature_entries, params array,
 * and the oplus_ocpb_param_set itself.
 * Does NOT free the hierarchical index — use ocpb_param_set_free_with_index
 * for full cleanup including index and per-module mutexes.
 */
void oplus_ocpb_param_set_free(struct oplus_ocpb_param_set *ps)
{
	if (!ps)
		return;
	kfree(ps->module_entries);
	kfree(ps->feature_entries);
	kfree(ps->params);
	kfree(ps->string_pool);
	kfree(ps);
}
#ifdef CONFIG_OPLUS_OCPB_TEST_API
EXPORT_SYMBOL_GPL(oplus_ocpb_param_set_free);
#endif

/**
 * ocpb_parse_into_staging() - validate and parse a raw OCPB firmware buffer
 *
 * See oplus_ocpb.h for the full contract.
 */
int ocpb_parse_into_staging(const u8 *buf, size_t len,
			     struct oplus_ocpb_param_set **out_staging)
{
	struct oplus_ocpb_param_set *ps = NULL;
	const struct ocpb_header *hdr;
	struct ocpb_table_geometry geo = {};
	int ret;

	*out_staging = NULL;

	ret = ocpb_validate_header(buf, len, &hdr, &geo);
	if (ret)
		return ret;

	ret = ocpb_validate_table_bounds(&geo);
	if (ret)
		return ret;

	ret = ocpb_verify_signature(buf, hdr, &geo);
	if (ret)
		return ret;

	ret = ocpb_apply_pifo_gate(buf, len, hdr);
	if (ret) {
		pr_err("oplus_ocpb: PIFO gate rejected firmware: %d\n", ret);
		return ret;
	}

	ret = ocpb_alloc_staging(buf, hdr, &geo, &ps);
	if (ret)
		return ret;

	ret = ocpb_parse_all_params(ps, buf, &geo);
	if (ret)
		goto err_cleanup;

	ret = ocpb_copy_table_metadata(ps, buf, &geo);
	if (ret)
		goto err_cleanup;

	*out_staging = ps;
	return 0;

err_cleanup:
	oplus_ocpb_param_set_free(ps);
	return ret;
}

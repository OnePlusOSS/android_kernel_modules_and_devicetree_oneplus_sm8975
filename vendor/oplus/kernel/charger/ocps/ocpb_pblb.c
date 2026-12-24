// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_pblb.c — generic PBLB (Parameter Block Layout Binary) parser
 *
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/string.h>
#include <linux/overflow.h>
#include <linux/unaligned.h>

#include "oplus_ocpb.h"
#include "ocpb_format.h"
#include "ocpb_pblb.h"

static const struct { u8 type; const char *name; } pblb_type_names[] = {
	{ PBLB_TYPE_S8,   "s8"   },
	{ PBLB_TYPE_U8,   "u8"   },
	{ PBLB_TYPE_S16,  "s16"  },
	{ PBLB_TYPE_U16,  "u16"  },
	{ PBLB_TYPE_S32,  "s32"  },
	{ PBLB_TYPE_U32,  "u32"  },
	{ PBLB_TYPE_S64,  "s64"  },
	{ PBLB_TYPE_U64,  "u64"  },
	{ PBLB_TYPE_BOOL, "bool" },
	{ PBLB_TYPE_STR,  "str"  },
	{ PBLB_TYPE_BLOB, "blob" },
};

const char *ocpb_pblb_scalar_type_name(u8 type)
{
	int i;

	for (i = 0; i < (int)ARRAY_SIZE(pblb_type_names); i++)
		if (pblb_type_names[i].type == type)
			return pblb_type_names[i].name;
	return "unknown";
}
EXPORT_SYMBOL_GPL(ocpb_pblb_scalar_type_name);

int ocpb_pblb_elem_size(u8 type)
{
	switch (type) {
	case PBLB_TYPE_S8:
	case PBLB_TYPE_U8:
	case PBLB_TYPE_BOOL:
		return 1;
	case PBLB_TYPE_S16:
	case PBLB_TYPE_U16:
		return 2;
	case PBLB_TYPE_S32:
	case PBLB_TYPE_U32:
		return 4;
	case PBLB_TYPE_S64:
	case PBLB_TYPE_U64:
		return 8;
	case PBLB_TYPE_STR:
	case PBLB_TYPE_BLOB:
	default:
		return -1;
	}
}

static bool pblb_name_ok(const u8 *strpool, u16 strpool_size, u16 name_off)
{
	u16 j;

	if (name_off >= strpool_size)
		return false;
	for (j = name_off; j < strpool_size; j++) {
		if (strpool[j] == '\0')
			return true;
	}
	return false;
}

static const char *pblb_name_ptr(const u8 *strpool, u16 strpool_size, u16 name_off)
{
	if (!pblb_name_ok(strpool, strpool_size, name_off))
		return NULL;
	return (const char *)(strpool + name_off);
}

/* Parsed PBLB layout computed from header validation. */
struct pblb_layout {
	const struct pblb_hdr *hdr;
	const u8 *descs;
	const u8 *strpool;
	const u8 *data;
	u16 strpool_sz;
	u32 data_sz;
};

static int pblb_validate_hdr(const u8 *blob, size_t blob_len, int depth,
			     struct pblb_layout *lay)
{
	size_t desc_sz, total_body;

	if (depth > (int)OCPB_PBLB_MAX_DEPTH) {
		pr_err("oplus_ocpb: PBLB: nesting depth %d exceeds limit %u\n",
		       depth, OCPB_PBLB_MAX_DEPTH);
		return -E2BIG;
	}

	if (blob_len < sizeof(struct pblb_hdr)) {
		pr_err("oplus_ocpb: PBLB: blob too small (%zu)\n", blob_len);
		return -EINVAL;
	}

	lay->hdr = (const struct pblb_hdr *)blob;

	if (le32_to_cpu(lay->hdr->magic) != PBLB_MAGIC) {
		pr_err("oplus_ocpb: PBLB: magic mismatch\n");
		return -EINVAL;
	}

	if (le16_to_cpu(lay->hdr->version) != PBLB_VERSION) {
		pr_err("oplus_ocpb: PBLB: unsupported version %u\n",
		       le16_to_cpu(lay->hdr->version));
		return -EPROTO;
	}

	if (check_mul_overflow((size_t)le16_to_cpu(lay->hdr->field_count),
			       sizeof(struct pblb_field_desc), &desc_sz)) {
		pr_err("oplus_ocpb: PBLB: descriptor table size overflow\n");
		return -EINVAL;
	}

	if (check_add_overflow(desc_sz,
			       (size_t)le16_to_cpu(lay->hdr->strpool_size),
			       &total_body) ||
	    check_add_overflow(total_body,
			       (size_t)le32_to_cpu(lay->hdr->data_size),
			       &total_body) ||
	    total_body > blob_len - sizeof(struct pblb_hdr)) {
		pr_err("oplus_ocpb: PBLB: total layout exceeds blob (%zu)\n",
		       blob_len);
		return -EINVAL;
	}

	lay->descs = blob + sizeof(struct pblb_hdr);
	lay->strpool = lay->descs + desc_sz;
	lay->strpool_sz = le16_to_cpu(lay->hdr->strpool_size);
	lay->data = lay->strpool + lay->strpool_sz;
	lay->data_sz = le32_to_cpu(lay->hdr->data_size);
	return 0;
}

static int pblb_parse_scalar_array(u8 elem_type, u32 elem_count,
				   const u8 *data_area, u32 data_size,
				   const struct ocpb_pblb_visitor *visitor,
				   void *ctx)
{
	int elem_sz = ocpb_pblb_elem_size(elem_type);
	size_t need;

	if (elem_sz < 0) {
		pr_err("oplus_ocpb: PBLB: unknown scalar elem_type %u\n",
		       elem_type);
		return -EINVAL;
	}

	if (check_mul_overflow((size_t)elem_count, (size_t)elem_sz, &need) ||
	    need > (size_t)data_size) {
		pr_err("oplus_ocpb: PBLB: scalar array out of bounds\n");
		return -EINVAL;
	}

	if (visitor && visitor->on_field)
		return visitor->on_field(ctx, NULL, elem_type,
					 data_area, elem_count, (u32)elem_sz);
	return 0;
}

static int pblb_validate_blob_bounds(u32 data_off, u32 data_size,
				     const u8 **nested, u32 *nested_sz)
{
	size_t end;

	if (data_size < 4 ||
	    check_add_overflow((size_t)data_off, 4U, &end) ||
	    end > (size_t)data_size) {
		pr_err("oplus_ocpb: PBLB: BLOB prefix out of bounds\n");
		return -EINVAL;
	}
	*nested = *nested + data_off;
	*nested_sz = get_unaligned_le32(*nested);
	if (check_add_overflow(end, (size_t)*nested_sz, &end) ||
	    end > (size_t)data_size) {
		pr_err("oplus_ocpb: PBLB: nested BLOB out of bounds\n");
		return -EINVAL;
	}
	return 0;
}

static int pblb_parse_blob_field(const char *fname, u32 fcount,
				 u32 data_off, const u8 *data_area,
				 u32 data_size, u8 top_flags,
				 int depth,
				 const struct ocpb_pblb_visitor *visitor,
				 void *ctx)
{
	u32 nested_sz;
	const u8 *nested = data_area;
	int ret;

	if ((top_flags & PBLB_FLAG_ARRAY) != 0) {
		pr_err("oplus_ocpb: PBLB: ARRAY struct must not contain BLOB fields (C.3)\n");
		return -EINVAL;
	}

	if (fcount != 1) {
		pr_err("oplus_ocpb: PBLB: BLOB field count must be 1\n");
		return -EINVAL;
	}

	ret = pblb_validate_blob_bounds(data_off, data_size, &nested, &nested_sz);
	if (ret)
		return ret;

	if (visitor && visitor->on_blob_start) {
		ret = visitor->on_blob_start(ctx, fname, nested_sz);
		if (ret)
			return ret;
	}

	ret = ocpb_pblb_parse(nested + 4, nested_sz, depth + 1, visitor, ctx);
	if (ret)
		return ret;

	if (visitor && visitor->on_blob_end)
		return visitor->on_blob_end(ctx, fname);
	return 0;
}

static int pblb_parse_scalar_field(const char *fname, u8 ftype,
				   u32 fcount, u32 data_off,
				   const u8 *data_area, u32 data_size,
				   const struct ocpb_pblb_visitor *visitor,
				   void *ctx)
{
	int elem_sz = ocpb_pblb_elem_size(ftype);
	size_t need, blob_end;

	if (elem_sz < 0) {
		pr_err("oplus_ocpb: PBLB: unknown field type 0x%02x (%s)\n",
		       ftype, ocpb_pblb_scalar_type_name(ftype));
		return -EINVAL;
	}

	if (check_mul_overflow((size_t)fcount, (size_t)elem_sz, &need) ||
	    check_add_overflow((size_t)data_off, need, &blob_end) ||
	    blob_end > (size_t)data_size) {
		pr_err("oplus_ocpb: PBLB: field data out of bounds\n");
		return -EINVAL;
	}

	if (visitor && visitor->on_field)
		return visitor->on_field(ctx, fname, ftype,
					 data_area + data_off,
					 fcount, (u32)elem_sz);
	return 0;
}

int ocpb_pblb_parse(const u8 *blob, size_t blob_len, int depth,
		    const struct ocpb_pblb_visitor *visitor, void *ctx)
{
	struct pblb_layout lay;
	u32 i, field_count;
	int ret;

	ret = pblb_validate_hdr(blob, blob_len, depth, &lay);
	if (ret)
		return ret;
	field_count = le16_to_cpu(lay.hdr->field_count);
	if (lay.hdr->elem_type != PBLB_ELEM_STRUCT) {
		if (field_count != 0) {
			pr_err("oplus_ocpb: PBLB: non-struct with field_count != 0\n");
			return -EINVAL;
		}
		return pblb_parse_scalar_array(lay.hdr->elem_type,
			    le32_to_cpu(lay.hdr->count), lay.data,
			    lay.data_sz, visitor, ctx);
	}
	if (field_count == 0) {
		pr_err("oplus_ocpb: PBLB: struct with zero fields\n");
		return -EINVAL;
	}
	for (i = 0; i < field_count; i++) {
		const struct pblb_field_desc *fd =
			(const struct pblb_field_desc *)(lay.descs +
				(size_t)i * sizeof(struct pblb_field_desc));
		const char *fname = pblb_name_ptr(lay.strpool, lay.strpool_sz,
						  le16_to_cpu(fd->name_off));
		if (!fname) {
			pr_err("oplus_ocpb: PBLB: invalid field name_off %u\n",
			       le16_to_cpu(fd->name_off));
			return -EINVAL;
		}
		if (fd->type == PBLB_TYPE_BLOB)
			ret = pblb_parse_blob_field(fname, le32_to_cpu(fd->count),
				    le32_to_cpu(fd->data_off), lay.data,
				    lay.data_sz, lay.hdr->flags, depth,
				    visitor, ctx);
		else
			ret = pblb_parse_scalar_field(fname, fd->type,
				    le32_to_cpu(fd->count),
				    le32_to_cpu(fd->data_off), lay.data,
				    lay.data_sz, visitor, ctx);
		if (ret)
			return ret;
	}
	return 0;
}
EXPORT_SYMBOL_GPL(ocpb_pblb_parse);
EXPORT_SYMBOL_GPL(ocpb_pblb_elem_size);

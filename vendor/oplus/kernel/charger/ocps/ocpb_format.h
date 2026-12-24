/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * ocpb_format.h — OCPB binary wire-format packed structures and constants
 *
 * __packed prevents compiler padding; static_assert size guards catch ABI
 * drift at compile time.  Include <linux/build_bug.h> before this header.
 *
 * This header is ocps/-internal.  External callers use oplus_ocpb.h only.
 */

#ifndef _OCPB_FORMAT_H_
#define _OCPB_FORMAT_H_

#include <linux/types.h>
#include <linux/build_bug.h>

/* -----------------------------------------------------------------------
 * Wire-format constants
 * ----------------------------------------------------------------------- */

/** OCPB header magic bytes in little-endian order: 'O','C','P','B'. */
#define OCPB_MAGIC_LE		0x4250434FU

/** Only format major version 1 is supported by this implementation. */
#define OCPB_FMT_MAJOR		1U

/** Header is always exactly 64 bytes. */
#define OCPB_HEADER_SIZE	64U

/** Maximum OCPB relative path name length (excluding NUL). */
#define OPLUS_OCPB_FW_NAME_MAX	128U

/**
 * Param-entry tail-8-byte semantics:
 *
 *   PARAM_FLAG_INLINE      tail[0..data_size-1] = scalar little-endian value
 *   PARAM_FLAG_TAIL_IS_EXT tail[0..3]=extOffset (u32 LE), tail[4..7]=extSize
 *
 * The two flags are mutually exclusive; having both set is a format error.
 * When flags == 0 (legacy / format 1.0), interpret by type + data_size.
 */
#define PARAM_FLAG_INLINE	0x01U
#define PARAM_FLAG_TAIL_IS_EXT	0x02U

/** Signature algorithm field values (wire format; see docs §5.1). */
#define OCPB_SIG_ALGO_NONE			0x00U
#define OCPB_SIG_ALGO_ED25519			0x01U
/**
 * RSA PKCS#1 v1.5 + SHA-256 (same value as doc table 0x02 = RSA).
 * Name aliases PKCS#1 v1.5 padding over SHA-256 message hash.
 */
#define OCPB_SIG_ALGO_RSA_PKCS1_SHA256		0x02U

/** Prefix length before raw RSA signature: key_id (4) + reserved (28). */
#define OCPB_SIG_RSA_PREFIX_LEN			32U

/** File-type field values. */
#define OCPB_FILE_TYPE_BASE	0x01U
#define OCPB_FILE_TYPE_PATCH	0x02U

/* -----------------------------------------------------------------------
 * Path validation extern declarations + @ instance constants (PATH-SCALE-01..05)
 *
 * Unified implementations in ocpb_validate.c. All OCPS modules must call
 * these extern functions instead of local static copies (PATH-SCALE-04).
 * ----------------------------------------------------------------------- */

/** Separator between module name and instance number (PATH-SCALE-01). */
#define OCPB_MODULE_INST_SEPARATOR	'@'

/** Max digit count after @ separator (e.g. @999 → 3 digits). */
#define OCPB_MAX_MODULE_INST_DIGITS	3U

/** Max module name length (including @instance suffix). */
#define OCPB_MAX_MODULE_NAME		64U

extern int ocpb_path_char_ok(char c);
extern int ocpb_validate_path_chars(const char *path);
extern int ocpb_validate_symbolic_path(const char *path); /* any depth */
extern int ocpb_validate_feature_path(const char *path);  /* exactly one dot */
extern int ocpb_validate_module_name(const char *module);

/* -----------------------------------------------------------------------
 * OCPB Header (64 bytes, at offset 0)
 * ----------------------------------------------------------------------- */

struct ocpb_header {
	__le32	magic;			/* 0x4250434F */
	__le16	format_version_major;	/* = 1 */
	__le16	format_version_minor;	/* 0=legacy; 1=tail-flags contract */
	__le16	file_version_major;
	__le16	file_version_minor;
	__u8	file_type;		/* 0x01=base, 0x02=patch */
	__u8	sig_algorithm;		/* 0x00=none; 0x01=Ed25519 (unsupported in kernel 01.2+); 0x02=RSA PKCS#1 v1.5 + SHA-256 (supported) */
	__le16	flags;			/* reserved, must be 0 */
	__le32	total_size;		/* total file bytes incl. signature */
	__le32	header_size;		/* = 64 */
	__le16	module_count;
	__le16	feature_count;
	__le32	param_count;
	__le32	module_table_offset;
	__le32	param_table_offset;
	__le32	feature_table_offset;
	__le32	string_pool_offset;
	__le32	string_pool_size;
	__le32	sig_offset;		/* 0 when sig_algorithm == NONE */
	__le32	sig_size;		/* 0 when sig_algorithm == NONE */
	__le32	project_info_offset;	/* 0 = no PIFO (D-16-3) */
} __packed;

static_assert(sizeof(struct ocpb_header) == OCPB_HEADER_SIZE,
	      "ocpb_header size mismatch — check __packed and field widths");

/* -----------------------------------------------------------------------
 * Module Table Entry (24 bytes each, N = module_count)
 * ----------------------------------------------------------------------- */

struct ocpb_module_entry {
	__le16	module_id;
	__u8	mod_version_major;
	__u8	mod_version_minor;
	__le32	name_offset;		/* byte offset into string pool */
	__le16	param_count;
	__le16	feature_count;
	__le32	first_param_index;
	__le32	first_feature_index;
	__u8	flags;			/* module-level flags (reserved) */
	__u8	reserved[3];
} __packed;

static_assert(sizeof(struct ocpb_module_entry) == 24U,
	      "ocpb_module_entry size mismatch");

/* -----------------------------------------------------------------------
 * Param Table Entry (24 bytes each, M = param_count)
 *
 * tail[8] semantics are governed by the flags field:
 *   PARAM_FLAG_TAIL_IS_EXT: tail[0..3] = extOffset, tail[4..7] = extSize
 *   PARAM_FLAG_INLINE:      tail[0..data_size-1] = scalar LE
 *   flags == 0 (legacy):    interpret by type + data_size
 * ----------------------------------------------------------------------- */

struct ocpb_param_entry {
	__le16	param_id;
	__le16	module_id;
	__le16	feature_id;
	__u8	type;			/* OCPB type encoding (0=uint8..0x20=pblb) */
	__u8	flags;			/* PARAM_FLAG_* — see above */
	__le32	name_offset;		/* byte offset into string pool */
	__le32	data_size;		/* logical value size in bytes */
	__u8	tail[8];		/* semantics per flags; see above */
} __packed;

static_assert(sizeof(struct ocpb_param_entry) == 24U,
	      "ocpb_param_entry size mismatch");

/* -----------------------------------------------------------------------
 * Feature Table Entry (12 bytes each, K = feature_count)
 * ----------------------------------------------------------------------- */

struct ocpb_feature_entry {
	__le16	feature_id;
	__le16	module_id;
	__le32	name_offset;		/* byte offset into string pool */
	__u8	enabled;
	__u8	padding[3];
} __packed;

static_assert(sizeof(struct ocpb_feature_entry) == 12U,
	      "ocpb_feature_entry size mismatch");

/* -----------------------------------------------------------------------
 * PIFO (Project Info) Header (8 bytes)
 *
 * Located at buf[project_info_offset] when project_info_offset != 0.
 * Immediately follows the fixed header.  The variable-length payload
 * matches OCPS `ocps-ocpb` PIFO v1 (see encode_pifo in lib.rs /
 * decode_pifo_bytes in read.rs): u32 code_count, code_count×le32
 * project_code, u32 region_count, region_count bytes, u32 phase_count,
 * phase_count bytes, then 0..3 alignment padding zeros to a 4-byte boundary.
 *
 * D-16 enforcement:
 *   project_info_offset == 0  →  no PIFO (D-16-3, allowed)
 *   project_info_offset != 0  →  parse magic + identity; failure = -EPROTO
 *   Falling back from "PIFO present but gate failed" to "no PIFO" is
 *   PROHIBITED (CONTEXT §D-16-3).
 * ----------------------------------------------------------------------- */

/** PIFO section magic bytes: {'P','I','F','O'} */
#define PIFO_MAGIC_BYTES	"PIFO"

/**
 * DoS-prevention upper bounds for PIFO variable-length identity arrays.
 * The actual count is derived from available bytes; these caps prevent
 * pathologically large PIFO sections from exhausting kernel scan loops.
 */
#define OPLUS_OCPB_PIFO_MAX_PROJECTS	32U
/**
 * Max elements in PIFO v1 length-prefixed u8 lists (`project_region`,
 * `hardware_phase`).  OCPS decode is unbounded; this caps kernel work.
 */
#define OPLUS_OCPB_PIFO_MAX_LIST_U8	256U
/** ocps-core `PCB_VERSION_MAX`: each PIFO hardware_phase byte must be < this. */
#define OPLUS_OCPB_PIFO_PCB_VERSION_MAX	54U

struct ocpb_pifo_header {
	__u8	magic[4];		/* {'P','I','F','O'} */
	__le16	version;		/* PIFO format version */
	__u8	reserved[2];		/* must be 0 */
} __packed;

static_assert(sizeof(struct ocpb_pifo_header) == 8U,
	      "ocpb_pifo_header size mismatch");

/* -----------------------------------------------------------------------
 * Manifest PIFO scoring constants and structures (Phase 06)
 *
 * ×2 integer scoring avoids kernel floating-point (SCORE-03 + Claude's
 * Discretion).  Divide by 2 for human-readable values.
 * ----------------------------------------------------------------------- */

/** code scoring (×2): unique match = 3×2 = 6, non-unique = 2×2 = 4 */
#define OCPB_PIFO_SCORE_CODE_UNIQUE		6U
#define OCPB_PIFO_SCORE_CODE_NONUNIQUE		4U

/** region scoring (×2): unique = 2×2 = 4, non-unique = 1×2 = 2, unconstrained = 0 */
#define OCPB_PIFO_SCORE_REGION_UNIQUE		4U
#define OCPB_PIFO_SCORE_REGION_NONUNIQUE	2U
#define OCPB_PIFO_SCORE_REGION_UNCONSTRAINED	0U

/** phase scoring (×2): unique = 1×2 = 2, non-unique = 0.5×2 = 1, unconstrained = 0 */
#define OCPB_PIFO_SCORE_PHASE_UNIQUE		2U
#define OCPB_PIFO_SCORE_PHASE_NONUNIQUE		1U
#define OCPB_PIFO_SCORE_PHASE_UNCONSTRAINED	0U

/** battery_type scoring (×2): exact match = 2×2 = 4, unconstrained = 0 */
#define OCPB_PIFO_SCORE_BATTERY_TYPE_UNIQUE	4U
#define OCPB_PIFO_SCORE_BATTERY_TYPE_UNCONSTRAINED	0U

/** P1 exact-match ceiling and P3 empty score */
#define OCPB_PIFO_SCORE_MAX			16U
#define OCPB_PIFO_SCORE_EMPTY			0U

/** Manifest compact short-form parsing constants (SCAN-02) */
#define OCPB_MANIFEST_LINE_SEPARATOR		'|'
#define OCPB_PIFO_SUMMARY_FIELD_SEPARATOR	'|'
#define OCPB_PIFO_SUMMARY_VALUE_SEPARATOR	','
#define OCPB_PIFO_SUMMARY_COUNT_SEPARATOR	':'
#define OCPB_PIFO_SUMMARY_EMPTY_MARKER		'N'
#define OCPB_PIFO_SUMMARY_CODE_PREFIX		'C'
#define OCPB_PIFO_SUMMARY_REGION_PREFIX		'R'
#define OCPB_PIFO_SUMMARY_PHASE_PREFIX		'P'
#define OCPB_PIFO_SUMMARY_BATTERY_TYPE_PREFIX	'B'
#define OCPB_PIFO_SUMMARY_MAX_LEN		512U

/** Battery type string max length (matches OPLUS_BATTERY_TYPE_LEN in gauge). */
#define OPLUS_OCPB_BATTERY_TYPE_LEN		16U

/** Maximum manifest candidates per load cycle (T-06-06 DoS bound). */
#define OCPB_MAX_MANIFEST_CANDIDATES		64U

/**
 * struct ocpb_pifo_summary — parsed PIFO compact short-form from manifest
 *
 * Populated by ocpb_parse_pifo_summary().  When pifo_empty is true,
 * all count fields are zero and the arrays are unused.
 */
struct ocpb_pifo_summary {
	u32 codes[OPLUS_OCPB_PIFO_MAX_PROJECTS];
	u32 code_count;
	u8  regions[OPLUS_OCPB_PIFO_MAX_LIST_U8];
	u32 region_count;
	u8  phases[OPLUS_OCPB_PIFO_MAX_LIST_U8];
	u32 phase_count;
	char battery_type[OPLUS_OCPB_BATTERY_TYPE_LEN + 1];
	bool has_battery_type;
	bool pifo_empty;
};

/**
 * struct ocpb_manifest_candidate — one manifest entry with scoring data
 *
 * name:      OCPB relative path from manifest (e.g. "ocps/product_20021_E1.ocpb")
 * summary:   parsed PIFO compact short-form data
 * total_score: sum of code/region/phase sub-scores (×2 integer, 0–12)
 * excluded:  true when device code not in candidate's code list → skip
 * selected:  true for the candidate that was finally committed as active
 */
struct ocpb_manifest_candidate {
	char name[OPLUS_OCPB_FW_NAME_MAX];
	char pifo_summary_raw[OCPB_PIFO_SUMMARY_MAX_LEN];
	struct ocpb_pifo_summary summary;
	u32 total_score;
	u32 code_score;
	u32 region_score;
	u32 phase_score;
	u32 battery_type_score;
	bool excluded;
	bool selected;
};

/* Manifest parsing and scoring function declarations (ocps/ internal). */

/**
 * struct ocpb_device_identity — device identity for PIFO matching and scoring
 *
 * project_code: get_project() → u32 project code
 * region:       get_Operator_Version() → u8 region
 * phase:        get_PCB_Version() → u8 hardware phase
 */
struct ocpb_device_identity {
	u32 project_code;
	u8  region;
	u8  phase;
	char battery_type[OPLUS_OCPB_BATTERY_TYPE_LEN + 1];
	bool has_battery_type;
};

int ocpb_read_device_identity(struct ocpb_device_identity *id);

int ocpb_parse_manifest_line(const char *line, size_t line_len,
			     struct ocpb_manifest_candidate *out);
int ocpb_parse_pifo_summary(const char *summary_str, size_t summary_len,
			     struct ocpb_pifo_summary *out);
int ocpb_pifo_score_manifest(const struct ocpb_pifo_summary *summary,
			     const struct ocpb_device_identity *dev_id,
			     struct ocpb_manifest_candidate *out);

/* -----------------------------------------------------------------------
 * OCPB param_entry.type
 *
 * Applies ONLY to struct ocpb_param_entry.type.  Do NOT use for PBLB
 * field_desc.type (see PBLB_TYPE_* below, appendix C.4).
 * ----------------------------------------------------------------------- */

#define OCPB_TYPE_UINT8			0U
#define OCPB_TYPE_UINT16		1U
#define OCPB_TYPE_UINT32		2U
#define OCPB_TYPE_UINT64		3U
#define OCPB_TYPE_INT8			4U
#define OCPB_TYPE_INT16			5U
#define OCPB_TYPE_INT32			6U
#define OCPB_TYPE_INT64			7U
#define OCPB_TYPE_BOOL			8U
#define OCPB_TYPE_STRING		9U
#define OCPB_TYPE_UINT32_ARRAY		10U
#define OCPB_TYPE_INT32_ARRAY		11U
#define OCPB_TYPE_BLOB_LEGACY		12U
/** Ext-pool payload is a nested PBLB blob (field types use PBLB_TYPE_*). */
#define OCPB_TYPE_PBLB			0x20U

/* -----------------------------------------------------------------------
 * PBLB (Parameter Block Layout Binary) — appendix C.2 / C.4
 *
 * Located in ext pool when ocpb_param_entry.type == OCPB_TYPE_PBLB.
 * pblb_field_desc.type uses PBLB_TYPE_* (NOT OCPB_TYPE_*).
 * ----------------------------------------------------------------------- */

/** PBLB magic: 'P','B','L','B' in little-endian order */
#define PBLB_MAGIC		0x424C4250U

/** PBLB wire-format version supported by this implementation. */
#define PBLB_VERSION		0x0001U

/** pblb_hdr.elem_type: struct layout with field descriptors (C.4). */
#define PBLB_ELEM_STRUCT	0x10U

/** pblb_field_desc.type — appendix C.4 (distinct from OCPB_TYPE_*). */
#define PBLB_TYPE_S8			0x01U
#define PBLB_TYPE_U8			0x02U
#define PBLB_TYPE_S16			0x03U
#define PBLB_TYPE_U16			0x04U
#define PBLB_TYPE_S32			0x05U
#define PBLB_TYPE_U32			0x06U
#define PBLB_TYPE_S64			0x07U
#define PBLB_TYPE_U64			0x08U
#define PBLB_TYPE_BOOL			0x09U
#define PBLB_TYPE_STR			0x0AU
/** Nested size-prefixed PBLB (field_desc.type only; same value as PBLB_ELEM_STRUCT). */
#define PBLB_TYPE_BLOB			0x10U

/** flags bit values in struct pblb_hdr. */
#define PBLB_FLAG_ARRAY		0x01U	/* count > 1 array of elements */

/**
 * DoS-prevention upper bound for PBLB recursive nesting depth.
 * Prevents kernel stack exhaustion in recursive ocpb_pblb_parse() calls.
 */
#define OCPB_PBLB_MAX_DEPTH	8U

struct pblb_hdr {
	__le32	magic;		/* PBLB_MAGIC */
	__le16	version;	/* PBLB_VERSION = 1 */
	__u8	elem_type;	/* PBLB_ELEM_* */
	__u8	flags;		/* PBLB_FLAG_* */
	__le32	count;		/* record / element count */
	__le16	field_count;	/* struct field count; 0 for non-struct */
	__le16	strpool_size;	/* string pool byte count */
	__le32	data_size;	/* data area byte count */
} __packed;

static_assert(sizeof(struct pblb_hdr) == 20U,
	      "pblb_hdr size mismatch — check __packed and field widths");

struct pblb_field_desc {
	__le16	name_off;	/* field name offset in PBLB string pool */
	__u8	type;		/* PBLB_TYPE_* (C.4); not ocpb_param_entry.type */
	__u8	reserved;
	__le32	data_off;	/* field data offset within data area */
	__le32	count;		/* field element count */
} __packed;

static_assert(sizeof(struct pblb_field_desc) == 12U,
	      "pblb_field_desc size mismatch");

/* -----------------------------------------------------------------------
 * Internal function declaration (implemented in ocpb_pifo.c)
 *
 * Called from ocpb_parse.c after the header has been validated and before
 * the parameter-index is built.
 * ----------------------------------------------------------------------- */

struct ocpb_header; /* forward declared above — avoid include cycle */

/**
 * ocpb_apply_pifo_gate() - enforce D-16 device-identity compatibility
 * @buf: raw firmware buffer (same pointer passed to ocpb_parse_into_staging)
 * @len: firmware size in bytes
 * @hdr: pointer to the already-validated ocpb_header in buf
 *
 * D-16-3: if hdr->project_info_offset == 0, returns 0 immediately.
 * D-16-1/2: if non-zero, validates PIFO magic and checks device identity.
 *
 * NEVER returns 0 to simulate "no PIFO" when the PIFO section is present
 * but validation has failed — failure returns -EPROTO (CONTEXT D-16).
 *
 * Returns 0 if the firmware is compatible with this device, -EPROTO if
 * the PIFO identity check fails, or another negative errno on format error.
 */
int ocpb_apply_pifo_gate(const u8 *buf, size_t len,
			 const struct ocpb_header *hdr);

/* -----------------------------------------------------------------------
 * PBLB parser and RSA signature verifier declarations
 * (implemented in ocpb_pblb.c and ocpb_rsa_pkcs1_sha256.c)
 * ----------------------------------------------------------------------- */

struct ocpb_pblb_visitor; /* full definition in ocpb_pblb.h */

/**
 * ocpb_pblb_parse() - parse a PBLB blob, invoking visitor callbacks per field
 * @blob:     pointer to start of PBLB blob (at ext_offset in string pool)
 * @blob_len: available bytes in blob (= ext_size)
 * @depth:    current nesting depth (pass 0 at top level; max OCPB_PBLB_MAX_DEPTH)
 * @visitor:  field visitor interface (may be NULL for structural validation only)
 * @ctx:      caller-provided context passed to each visitor callback
 *
 * On failure, the caller must discard the entire base package (PBL-03).
 *
 * Returns 0 on success, negative errno on error.
 */
int ocpb_pblb_parse(const u8 *blob, size_t blob_len,
		    int depth,
		    const struct ocpb_pblb_visitor *visitor,
		    void *ctx);

/**
 * ocpb_verify_rsa_pkcs1_sha256() - verify RSA PKCS#1 v1.5 + SHA-256 OCPB signature
 * @buf:        raw firmware buffer starting at offset 0
 * @sig_offset: end of signed message; digest covers [0, sig_offset) per §5.1
 * @sig_size:   total signature region bytes from header; must be 32 + N where
 *              N is RSA modulus length (e.g. 2048-bit → N=256 → sig_size=288).
 *              Layout: buf[sig_offset .. sig_offset+31] = key_id + reserved,
 *              buf[sig_offset+32 .. sig_offset+sig_size-1] = raw RSA signature.
 *
 * Returns 0 on success, -EKEYREJECTED on crypto/verify failure, -ENOKEY if
 * key_id is unknown, -EINVAL on malformed signature region.
 */
int ocpb_verify_rsa_pkcs1_sha256(const u8 *buf, u32 sig_offset, u32 sig_size);

#endif /* _OCPB_FORMAT_H_ */

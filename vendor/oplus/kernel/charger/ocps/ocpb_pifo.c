// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_pifo.c — OCPB Project-Info (PIFO) D-16 device-identity gate
 *
 * PIFO v1/v2 wire format and semantics are aligned with the OCPS reference
 * implementation (Rust crates/ocps-ocpb):
 *   encode:  crates/ocps-ocpb/src/lib.rs  — fn encode_pifo()
 *   decode:  crates/ocps-ocpb/src/read.rs — fn decode_pifo_bytes()
 *
 * Layout (little-endian), starting at buf[project_info_offset]:
 *   [+0..4)   magic "PIFO"
 *   [+4..6)   version u16 (1=no battery_type; 2=has battery_type)
 *   [+6..8)   reserved u16 (toolchain writes 0)
 *   [+8..)    payload:
 *             u32 code_count;  code_count × u32 project_code;
 *             u32 region_count; region_count × u8 project_region;
 *             u32 phase_count;  phase_count × u8 hardware_phase;
 *   ─ PIFO v2 ─
 *             u32 battery_type_len; battery_type_len+1 bytes (NUL-terminated)
 *             optional 0..3 zero bytes so total PIFO length is 4-byte aligned
 *             (see encode_pifo pad in lib.rs).
 *
 * Device gate (same dimensions as ocps-cli read / OCPF project_info):
 *   • project_code list must be non-empty; device project must appear in it.
 *   • If region_count > 0, device region must appear in project_region bytes.
 *   • If phase_count > 0, device phase must appear in hardware_phase bytes.
 *   • If battery_type present (PIFO v2): device battery_type must exactly match;
 *     if device has no battery_type info, candidate is excluded (safe fail).
 *   • Empty region or phase list means that dimension does not constrain match
 *     (matches_project_filter semantics in ocps-ocpb/src/read.rs).
 *
 * D-16-3: project_info_offset == 0 → no PIFO, unconditionally allowed.
 *
 * CRITICAL: if PIFO is present but decode or identity check fails, return an
 * error — never succeed as if PIFO were absent.
 */

#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/unaligned.h>
#include <linux/of.h>
#include <linux/soc/qcom/smem.h>

#ifndef CONFIG_DISABLE_OPLUS_FUNCTION
#include <soc/oplus/system/boot_mode.h>
#include <soc/oplus/system/oplus_project.h>
#endif

#include "oplus_ocpb.h"
#include "ocpb_format.h"

#ifndef CONFIG_DISABLE_OPLUS_FUNCTION
static uint32_t ocpb_get_project(void)
{
	return get_project();
}

static uint8_t ocpb_get_region(void)
{
	int32_t op = get_Operator_Version();
	if (op < 0 || op > 255)
		return 0;
	return (uint8_t)op;
}

static uint8_t ocpb_get_pcb_version(void)
{
	int32_t pcb = get_PCB_Version();
	if (pcb < 0 || pcb > 255)
		return 0;
	return (uint8_t)pcb;
}

#else

static uint32_t ocpb_get_project(void)
{
	return 0;
}

static uint8_t ocpb_get_region(void)
{
	return 0;
}

static uint8_t ocpb_get_pcb_version(void)
{
	return 0;
}
#endif /* CONFIG_DISABLE_OPLUS_FUNCTION */

/*
 * Battery type determination — 1:1 replication of oplus_gauge_get_battery_type_str()
 * from oplus_chg_v2.ko (v2/mms/gauge/oplus_sili.c):
 *
 *   Platform-specific sources:
 *     - MTK:    /chosen "bat_type" → "silicon"/"graphite" tag search
 *     - UNISOC: module_param_string "battery_type"
 *     - QCOM:   SMEM or /chosen "bat_type" → "battery_type=" prefix extraction
 *   All cmdline paths gated by /soc/oplus_chg_core properties.
 *
 *   If no source provides battery_type, candidates requiring a specific
 *   battery_type are excluded (safe fail).
 */

/* ---- Constants (1:1 match oplus_sili.c) ---- */
#define OCPB_BAT_TYPE_MESSAGE_LEN	36
#define OCPB_SILICON_TYPE_TAG		"silicon"
#define OCPB_GRAPHITE_TYPE_TAG		"graphite"
#define OCPB_BATT_TYPE_TAG		"battery_type="
#define SMEM_OPLUS_CHG			127

/* ---- SMEM structure (1:1 match oplus_sili.h oplus_ap_feature_data) ---- */
struct ocpb_ap_feature_data {
	u32 size;
	u8 support_external_gauge;
	u8 support_adsp_voocphy;
	u8 support_150w_pps;
	u8 btbover_std_version;
	u32 abnormal_adapter_break_interval;
	u8 support_2s_battery_with_1s_pmic;
	u8 support_get_temp_by_subboard_ntc;
	u8 support_get_temp_by_subboard_ntc_adc_channel;
	u8 support_pmic_detect_bat;
	s8 battery_type_str[OPLUS_OCPB_BATTERY_TYPE_LEN];
	u8 support_identify_battery_by_adc;
};

/* ---- cmdline/DTS cache (1:1 match oplus_battype_get_cmdline) ---- */
static char ocpb_cmdline_cache[OCPB_BAT_TYPE_MESSAGE_LEN];

static const char *ocpb_battype_get_cmdline(void)
{
	struct device_node *chosen;
	const char *bat_type_str;

	if (ocpb_cmdline_cache[0] != '\0')
		return ocpb_cmdline_cache;

	chosen = of_find_node_by_path("/chosen");
	if (!chosen)
		return NULL;

	bat_type_str = of_get_property(chosen, "bat_type", NULL);
	of_node_put(chosen);

	if (!bat_type_str || bat_type_str[0] == '\0')
		return NULL;

	strscpy(ocpb_cmdline_cache, bat_type_str, sizeof(ocpb_cmdline_cache));
	return ocpb_cmdline_cache;
}

/* ---- Platform-specific battery_type acquisition (1:1 match oplus_gauge_get_battery_type_str) ---- */

static int ocpb_battype_from_smem(char *type)
{
	size_t smem_size;
	static struct ocpb_ap_feature_data *smem_data;

	if (!smem_data) {
		smem_data = (struct ocpb_ap_feature_data *)
			qcom_smem_get(QCOM_SMEM_HOST_ANY,
				      SMEM_OPLUS_CHG, &smem_size);
		if (IS_ERR_OR_NULL(smem_data)) {
			pr_err("oplus_ocpb: unable to acquire smem oplus chg entry\n");
			return -EINVAL;
		}
		if (smem_data->size != sizeof(struct ocpb_ap_feature_data)) {
			pr_err("oplus_ocpb: smem size invalid %u %zu\n",
			       smem_data->size,
			       sizeof(struct ocpb_ap_feature_data));
			return -EINVAL;
		}
		pr_info("oplus_ocpb: current battery type str = %s\n",
			smem_data->battery_type_str);
	}
	snprintf(type, OPLUS_OCPB_BATTERY_TYPE_LEN, "%s",
		 smem_data->battery_type_str);
	return 0;
}

static int ocpb_battype_from_cmdline_qcom(char *type)
{
	const char *cmd_line = ocpb_battype_get_cmdline();
	const char *str;

	if (!cmd_line)
		return -ENOTSUPP;

	str = strstr(cmd_line, OCPB_BATT_TYPE_TAG);
	if (!str)
		return -ENOTSUPP;
	str += strlen(OCPB_BATT_TYPE_TAG);

	scnprintf(type, OPLUS_OCPB_BATTERY_TYPE_LEN, "%s", str);
	return 0;
}

static int ocpb_get_battery_type_str(char *type)
{
	struct device_node *node;

	if (!type)
		return -ENOTSUPP;

	node = of_find_node_by_path("/soc/oplus_chg_core");
	if (!node)
		return -ENOTSUPP;

	if (of_property_read_bool(node, "oplus,battery_type_by_smem"))
		return ocpb_battype_from_smem(type);

	if (of_property_read_bool(node, "oplus,battery_type_by_cmdline"))
		return ocpb_battype_from_cmdline_qcom(type);

	return -ENOTSUPP;
}

/** PIFO format version written by ocps-ocpb encode_pifo (read.rs decode). */
#define OCPB_PIFO_WIRE_VERSION_V1		1U
#define OCPB_PIFO_WIRE_VERSION_V2		2U

static bool ocpb_pifo_rem_ok(size_t len, size_t off, size_t need)
{
	return off <= len && need <= len - off;
}

/**
 * ocpb_read_device_identity() - read current device identity (PIF-01)
 *
 * Returns 0 on success, -EPROTO if any component is unreadable (PIF-03).
 */
int ocpb_read_device_identity(struct ocpb_device_identity *id)
{
	unsigned int prj = ocpb_get_project();
	unsigned int op = ocpb_get_region();
	unsigned int pcb = ocpb_get_pcb_version();

	/* prj: 0 and 0xFFFFFFFF treated as unreadable (product / BSP contract). */
	if (prj == 0U || prj == 0xFFFFFFFFU) {
		pr_err("oplus_ocpb: device project_code unreadable (prj=%u)\n", prj);
		return -EPROTO;
	}
	if (op == 0xFFFFFFFFU || pcb == 0xFFFFFFFFU) {
		pr_err("oplus_ocpb: device region/phase unreadable (op=%u pcb=%u)\n",
		       op, pcb);
		return -EPROTO;
	}

	id->project_code = (u32)prj;
	id->region = (u8)op;
	id->phase = (u8)pcb;

	/* Battery type: 1:1 replication of oplus_gauge_get_battery_type_str(). */
	if (ocpb_get_battery_type_str(id->battery_type) == 0 &&
	    id->battery_type[0] != '\0') {
		id->has_battery_type = true;
	} else {
		id->battery_type[0] = '\0';
		id->has_battery_type = false;
	}

	pr_debug("oplus_ocpb: device battery_type = \"%s\"\n",
		 id->has_battery_type ? id->battery_type : "(none)");
	return 0;
}

/**
 * ocpb_u32_in_list() - true if @v equals any element of @list[0..n).
 */
static bool ocpb_u32_in_list(u32 v, const u32 *list, u32 n)
{
	u32 i;

	for (i = 0; i < n; i++) {
		if (list[i] == v)
			return true;
	}
	return false;
}

/**
 * ocpb_u8_in_list() - true if @v equals any element of @list[0..n).
 */
static bool ocpb_u8_in_list(u8 v, const u8 *list, u32 n)
{
	u32 i;

	for (i = 0; i < n; i++) {
		if (list[i] == v)
			return true;
	}
	return false;
}

static int ocpb_decode_pifo_u32_list(const u8 *d, size_t len, size_t *off,
				     u32 *list, u32 max_count, u32 *out_count)
{
	u32 count, i;

	if (!ocpb_pifo_rem_ok(len, *off, sizeof(u32)))
		return -EINVAL;
	count = le32_to_cpu(get_unaligned_le32(d + *off));
	*off += sizeof(u32);

	if (count == 0U || count > max_count)
		return -EINVAL;
	if (!ocpb_pifo_rem_ok(len, *off, (size_t)count * sizeof(u32)))
		return -EINVAL;

	for (i = 0; i < count; i++) {
		list[i] = le32_to_cpu(get_unaligned_le32(d + *off));
		*off += sizeof(u32);
	}
	*out_count = count;
	return 0;
}

static int ocpb_decode_pifo_u8_list(const u8 *d, size_t len, size_t *off,
				    u8 *list, u32 max_count, u32 *out_count)
{
	u32 count;

	if (!ocpb_pifo_rem_ok(len, *off, sizeof(u32)))
		return -EINVAL;
	count = le32_to_cpu(get_unaligned_le32(d + *off));
	*off += sizeof(u32);

	if (count > max_count)
		return -EINVAL;
	if (!ocpb_pifo_rem_ok(len, *off, count))
		return -EINVAL;

	memmove(list, d + *off, count);
	*off += count;
	*out_count = count;
	return 0;
}

static int ocpb_decode_pifo_battery_v2(const u8 *d, size_t len, size_t *off,
				       char *battery_type, bool *has_battery_type)
{
	u32 bat_type_len;

	if (!ocpb_pifo_rem_ok(len, *off, sizeof(u32)))
		return -EINVAL;
	bat_type_len = le32_to_cpu(get_unaligned_le32(d + *off));
	*off += sizeof(u32);

	if (bat_type_len > OPLUS_OCPB_BATTERY_TYPE_LEN)
		return -EINVAL;
	if (!ocpb_pifo_rem_ok(len, *off, bat_type_len + 1))
		return -EINVAL;

	if (bat_type_len > 0) {
		memmove(battery_type, d + *off, bat_type_len);
		battery_type[bat_type_len] = '\0';
		*has_battery_type = true;
	} else {
		battery_type[0] = '\0';
		*has_battery_type = false;
	}
	return 0;
}

/**
 * ocpb_decode_pifo_payload() - parse PIFO bytes after the 8-byte header
 *
 * Mirrors ocps-ocpb read.rs decode_pifo_bytes() for the payload that begins
 * at file offset project_info_offset + 8.
 *
 * Supports PIFO v1 (no battery_type) and v2 (with battery_type_len +
 * NUL-terminated battery_type string).
 *
 * On success returns 0; trailing bytes (alignment padding) are ignored if the
 * structural fields are fully contained in @len (same as the Rust decoder).
 */
static int ocpb_decode_pifo_payload(const u8 *d, size_t len,
				    u16 pifo_version,
				    u32 *codes, u32 *n_codes_out,
				    u8 *regions, u32 *n_regions_out,
				    u8 *phases, u32 *n_phases_out,
				    char *battery_type, bool *has_battery_type)
{
	size_t o = 0;
	u32 i, phase_count;
	int ret;

	ret = ocpb_decode_pifo_u32_list(d, len, &o, codes,
					OPLUS_OCPB_PIFO_MAX_PROJECTS, n_codes_out);
	if (ret)
		return ret;

	ret = ocpb_decode_pifo_u8_list(d, len, &o, regions,
				       OPLUS_OCPB_PIFO_MAX_LIST_U8, n_regions_out);
	if (ret)
		return ret;

	ret = ocpb_decode_pifo_u8_list(d, len, &o, phases,
				       OPLUS_OCPB_PIFO_MAX_LIST_U8, n_phases_out);
	if (ret)
		return ret;

	phase_count = *n_phases_out;
	for (i = 0; i < phase_count; i++) {
		if (phases[i] >= OPLUS_OCPB_PIFO_PCB_VERSION_MAX) {
			pr_err("oplus_ocpb: PIFO hardware_phase value %u out of range (max %u)\n",
			       phases[i], OPLUS_OCPB_PIFO_PCB_VERSION_MAX - 1U);
			return -EINVAL;
		}
	}

	if (pifo_version == OCPB_PIFO_WIRE_VERSION_V2) {
		ret = ocpb_decode_pifo_battery_v2(d, len, &o,
						  battery_type, has_battery_type);
		if (ret)
			return ret;
	} else {
		battery_type[0] = '\0';
		*has_battery_type = false;
	}

	return 0;
}

/**
 * ocpb_device_matches_pifo() - device vs decoded PIFO (OCPF OR-per-field)
 *
 * battery_type rule:
 *   - PIFO has no battery_type (v1 or v2 with len==0) → ignore this dimension
 *   - PIFO has battery_type → device battery_type must exactly match
 *   - Device has no battery_type info but PIFO requires one → mismatch (excluded)
 */
static bool ocpb_device_matches_pifo(const struct ocpb_device_identity *id,
				     const u32 *codes, u32 n_codes,
				     const u8 *regions, u32 n_regions,
				     const u8 *phases, u32 n_phases,
				     const char *pifo_battery_type,
				     bool pifo_has_battery_type)
{
	if (!ocpb_u32_in_list(id->project_code, codes, n_codes))
		return false;
	if (n_regions > 0U && !ocpb_u8_in_list(id->region, regions, n_regions))
		return false;
	if (n_phases > 0U && !ocpb_u8_in_list(id->phase, phases, n_phases))
		return false;

	/* battery_type: optional, must exactly match when present in PIFO. */
	if (pifo_has_battery_type) {
		if (!id->has_battery_type)
			return false; /* device can't verify → excluded */
		if (strncmp(id->battery_type, pifo_battery_type,
			    OPLUS_OCPB_BATTERY_TYPE_LEN + 1) != 0)
			return false; /* mismatch → excluded */
	}

	return true;
}

static int ocpb_pifo_validate_and_size(const u8 *buf, size_t len,
			      const struct ocpb_header *hdr,
			      const struct ocpb_pifo_header **out_ph,
			      const u8 **out_data, size_t *out_data_size)
{
	u32 pifo_off = le32_to_cpu(hdr->project_info_offset);
	u32 total_size = le32_to_cpu(hdr->total_size);
	u32 pifo_end, sig_off;
	const struct ocpb_pifo_header *ph;

	if (pifo_off == 0)
		return 1; /* sentinel: no PIFO, unconditionally allowed */

	if (pifo_off < OCPB_HEADER_SIZE ||
	    (u64)pifo_off + sizeof(*ph) > total_size) {
		pr_err("oplus_ocpb: project_info_offset %u out of range (total=%u)\n",
		       pifo_off, total_size);
		return -EINVAL;
	}

	ph = (const struct ocpb_pifo_header *)(buf + pifo_off);
	if (memcmp(ph->magic, PIFO_MAGIC_BYTES, 4) != 0) {
		pr_err("oplus_ocpb: PIFO magic mismatch at offset %u\n", pifo_off);
		return -EPROTO;
	}

	if (le16_to_cpu(ph->version) != OCPB_PIFO_WIRE_VERSION_V1 &&
	    le16_to_cpu(ph->version) != OCPB_PIFO_WIRE_VERSION_V2) {
		pr_err("oplus_ocpb: unsupported PIFO version %u (expected 1 or 2)\n",
		       le16_to_cpu(ph->version));
		return -EPROTO;
	}

	sig_off = le32_to_cpu(hdr->sig_offset);
	pifo_end = (hdr->sig_algorithm != OCPB_SIG_ALGO_NONE && sig_off > pifo_off)
		   ? sig_off : total_size;

	if (pifo_end <= pifo_off + (u32)sizeof(*ph)) {
		pr_err("oplus_ocpb: PIFO section truncated (no payload after header)\n");
		return -EINVAL;
	}

	*out_ph = ph;
	*out_data = buf + pifo_off + sizeof(*ph);
	*out_data_size = (size_t)pifo_end - (size_t)pifo_off - sizeof(*ph);
	return 0;
}

int ocpb_apply_pifo_gate(const u8 *buf, size_t len,
				 const struct ocpb_header *hdr)
{
	const struct ocpb_pifo_header *ph;
	const u8 *pifo_data;
	size_t pifo_data_size;
	u16 pifo_ver;
	int ret;
	u32 n_codes, n_regions, n_phases, codes[OPLUS_OCPB_PIFO_MAX_PROJECTS];
	u8 regions[OPLUS_OCPB_PIFO_MAX_LIST_U8], phases[OPLUS_OCPB_PIFO_MAX_LIST_U8];
	char pifo_battery_type[OPLUS_OCPB_BATTERY_TYPE_LEN + 1];
	bool pifo_has_battery_type;
	struct ocpb_device_identity dev_id;

	ret = ocpb_pifo_validate_and_size(buf, len, hdr, &ph, &pifo_data, &pifo_data_size);
	if (ret == 1)
		return 0; /* no PIFO */
	if (ret < 0)
		return ret;
	pifo_ver = le16_to_cpu(ph->version);
	ret = ocpb_read_device_identity(&dev_id);
	if (ret) {
		pr_err("oplus_ocpb: PIFO present but device identity unreadable (%d)\n", ret);
		return ret;
	}

	memset(pifo_battery_type, 0, sizeof(pifo_battery_type));
	pifo_has_battery_type = false;
	ret = ocpb_decode_pifo_payload(pifo_data, pifo_data_size, pifo_ver,
				       codes, &n_codes, regions, &n_regions,
				       phases, &n_phases,
				       pifo_battery_type, &pifo_has_battery_type);
	if (ret) {
		pr_err("oplus_ocpb: PIFO payload invalid (%d)\n", ret);
		return ret;
	}

	if (!ocpb_device_matches_pifo(&dev_id, codes, n_codes, regions, n_regions,
				       phases, n_phases,
				       pifo_battery_type, pifo_has_battery_type)) {
		pr_err("oplus_ocpb: PIFO identity mismatch — firmware not compatible\n");
		return -EPROTO;
	}

	pr_debug("oplus_ocpb: PIFO gate passed (v=%u c=%u r=%u p=%u bat=%s)\n",
		 pifo_ver, n_codes, n_regions, n_phases,
		 pifo_has_battery_type ? pifo_battery_type : "(none)");
	return 0;
}

/* -----------------------------------------------------------------------
 * Manifest PIFO compact short-form parsing and scoring (Phase 06)
 *
 * Format per SCAN-02 + battery_type extension:
 *   Manifest line:  <ocpb_relative_name>|<PIFO_summary>
 *   PIFO_summary:   <field>|<field>|<field>|<bat_type>   or just 'N' for empty
 *   Field:          <letter><count>:<val1>,<val2>,...   (count>0)
 *                   <letter><count>                      (count==0)
 *   Letters:        C = codes (u32), R = regions (u8), P = phases (u8)
 *   Battery type:   B:<string>   (optional trailing field after P)
 *                   e.g. "C1:24831|R0|P0|B:silicon"
 * ----------------------------------------------------------------------- */

/**
 * ocpb_parse_battery_field() - parse B:<string> battery_type field
 * @s:   current position in summary string (after 'B' prefix consumed)
 * @rem: remaining bytes in summary
 * @out: destination struct
 *
 * On success, updates *s and *rem past the parsed field.
 * Returns 0 on success, -EINVAL on malformed input.
 */
static int ocpb_parse_battery_field(const char **s, size_t *rem,
				    struct ocpb_pifo_summary *out)
{
	u32 i;

	if (*rem == 0 || (*s)[0] != OCPB_PIFO_SUMMARY_COUNT_SEPARATOR)
		return -EINVAL;
	(*s)++;
	(*rem)--;

	for (i = 0; *rem > 0 && (*s)[0] != OCPB_PIFO_SUMMARY_FIELD_SEPARATOR; i++) {
		if (i >= OPLUS_OCPB_BATTERY_TYPE_LEN)
			return -EINVAL;
		out->battery_type[i] = (*s)[0];
		(*s)++;
		(*rem)--;
	}
	if (i == 0)
		return -EINVAL; /* B: with empty string */

	out->battery_type[i] = '\0';
	out->has_battery_type = true;

	if (*rem > 0 && (*s)[0] == OCPB_PIFO_SUMMARY_FIELD_SEPARATOR) {
		(*s)++;
		(*rem)--;
	}
	return 0;
}

/**
 * ocpb_parse_value_list() - parse comma-separated values after count: prefix
 * @prefix: field letter (C/R/P)
 * @s:      current position (after ':' consumed)
 * @rem:    remaining bytes
 * @count:  declared value count
 * @out:    destination struct
 *
 * On success, updates *s and *rem past the parsed values and trailing '|'.
 * Returns 0 on success, -EINVAL on malformed input.
 */
static int ocpb_parse_u32_decimal(const char **s, size_t *rem, u32 *out_val)
{
	u32 val = 0;

	while (*rem > 0 && (*s)[0] >= '0' && (*s)[0] <= '9') {
		u32 digit = (u32)((*s)[0] - '0');

		if (val > (UINT_MAX - digit) / 10)
			return -EINVAL;
		val = val * 10 + digit;
		(*s)++;
		(*rem)--;
	}
	*out_val = val;
	return 0;
}

static int ocpb_store_value(char prefix, u32 val, struct ocpb_pifo_summary *out)
{
	if (prefix == OCPB_PIFO_SUMMARY_CODE_PREFIX) {
		if (out->code_count >= OPLUS_OCPB_PIFO_MAX_PROJECTS)
			return -EINVAL;
		out->codes[out->code_count++] = val;
	} else if (prefix == OCPB_PIFO_SUMMARY_REGION_PREFIX) {
		if (val > 255 || out->region_count >= OPLUS_OCPB_PIFO_MAX_LIST_U8)
			return -EINVAL;
		out->regions[out->region_count++] = (u8)val;
	} else {
		if (val > 255 || out->phase_count >= OPLUS_OCPB_PIFO_MAX_LIST_U8)
			return -EINVAL;
		out->phases[out->phase_count++] = (u8)val;
	}
	return 0;
}

/**
 * ocpb_parse_value_list() - parse comma-separated values after count: prefix
 * @prefix: field letter (C/R/P)
 * @s:      current position (after ':' consumed)
 * @rem:    remaining bytes
 * @count:  declared value count
 * @out:    destination struct
 *
 * On success, updates *s and *rem past the parsed values and trailing '|'.
 * Returns 0 on success, -EINVAL on malformed input.
 */
static int ocpb_parse_value_list(char prefix, const char **s, size_t *rem,
				 u32 count, struct ocpb_pifo_summary *out)
{
	u32 i;

	for (i = 0; i < count && *rem > 0; i++) {
		u32 val;
		int ret = ocpb_parse_u32_decimal(s, rem, &val);

		if (ret)
			return ret;

		ret = ocpb_store_value(prefix, val, out);
		if (ret)
			return ret;

		if (i < count - 1) {
			if (*rem == 0 || (*s)[0] != OCPB_PIFO_SUMMARY_VALUE_SEPARATOR)
				return -EINVAL;
			(*s)++;
			(*rem)--;
		}
	}

	if (*rem > 0) {
		if ((*s)[0] != OCPB_PIFO_SUMMARY_FIELD_SEPARATOR)
			return -EINVAL;
		(*s)++;
		(*rem)--;
	}
	return 0;
}

static int ocpb_parse_count_digits(const char **s, size_t *rem, u32 *out_count)
{
	u32 count = 0;

	while (*rem > 0 && (*s)[0] >= '0' && (*s)[0] <= '9') {
		u32 digit = (u32)((*s)[0] - '0');

		if (count > (UINT_MAX - digit) / 10)
			return -EINVAL;
		count = count * 10 + digit;
		(*s)++;
		(*rem)--;
	}
	*out_count = count;
	return 0;
}

static int ocpb_validate_parsed_count(char prefix, u32 initial, u32 count,
				      struct ocpb_pifo_summary *out)
{
	if (prefix == OCPB_PIFO_SUMMARY_CODE_PREFIX &&
	    out->code_count - initial != count)
		return -EINVAL;
	if (prefix == OCPB_PIFO_SUMMARY_REGION_PREFIX &&
	    out->region_count - initial != count)
		return -EINVAL;
	if (prefix == OCPB_PIFO_SUMMARY_PHASE_PREFIX &&
	    out->phase_count - initial != count)
		return -EINVAL;
	return 0;
}

static u32 ocpb_current_field_count(char prefix, struct ocpb_pifo_summary *out)
{
	if (prefix == OCPB_PIFO_SUMMARY_CODE_PREFIX)
		return out->code_count;
	if (prefix == OCPB_PIFO_SUMMARY_REGION_PREFIX)
		return out->region_count;
	return out->phase_count;
}

static int ocpb_parse_field_with_values(char prefix, const char **s, size_t *rem,
					u32 count, struct ocpb_pifo_summary *out)
{
	u32 initial_count;
	int ret;

	(*s)++;
	(*rem)--;
	initial_count = ocpb_current_field_count(prefix, out);
	ret = ocpb_parse_value_list(prefix, s, rem, count, out);
	if (ret)
		return ret;
	return ocpb_validate_parsed_count(prefix, initial_count, count, out);
}

/**
 * ocpb_parse_numeric_field() - parse C/R/P field with count and optional values
 * @prefix: field letter (C/R/P)
 * @s:      current position (after prefix consumed)
 * @rem:    remaining bytes
 * @out:    destination struct
 *
 * On success, updates *s and *rem past the parsed field.
 * Returns 0 on success, -EINVAL on malformed input.
 */
static int ocpb_parse_numeric_field(char prefix, const char **s, size_t *rem,
				    struct ocpb_pifo_summary *out)
{
	u32 count;
	int ret;
	bool at_end, has_separator;

	ret = ocpb_parse_count_digits(s, rem, &count);
	if (ret)
		return ret;

	at_end = (*rem == 0);
	has_separator = (!at_end && (*s)[0] == OCPB_PIFO_SUMMARY_COUNT_SEPARATOR);

	if (count > 0 && has_separator)
		return ocpb_parse_field_with_values(prefix, s, rem, count, out);

	if (count > 0)
		return -EINVAL; /* needs ':' + values but at end or wrong char */

	if (!at_end && (*s)[0] == OCPB_PIFO_SUMMARY_FIELD_SEPARATOR) {
		(*s)++;
		(*rem)--;
		return 0;
	}

	if (at_end)
		return 0; /* count==0 terminal field */

	return -EINVAL;
}


/**
 * ocpb_is_valid_summary_prefix() - check if char is a valid PIFO summary field prefix
 */
static bool ocpb_is_valid_summary_prefix(char c)
{
	return c == OCPB_PIFO_SUMMARY_CODE_PREFIX ||
	       c == OCPB_PIFO_SUMMARY_REGION_PREFIX ||
	       c == OCPB_PIFO_SUMMARY_PHASE_PREFIX ||
	       c == OCPB_PIFO_SUMMARY_BATTERY_TYPE_PREFIX;
}

/**
 * ocpb_parse_pifo_summary() - parse PIFO compact short-form summary string
 * @summary_str: PIFO summary portion of a manifest line
 * @summary_len: length of @summary_str (excluding NUL terminator)
 * @out:         destination struct, zeroed by caller
 *
 * "N" -> pifo_empty=true, all counts=0
 * "C1:20021|R1:225|P0" -> code_count=1, codes[0]=20021, region_count=1,
 *                         regions[0]=225, phase_count=0
 * "C1:24831|R0|P0|B:silicon" -> + battery_type="silicon"
 *
 * Returns 0 on success, -EINVAL on malformed input.
 */
int ocpb_parse_pifo_summary(const char *summary_str, size_t summary_len,
			    struct ocpb_pifo_summary *out)
{
	const char *s = summary_str;
	size_t rem = summary_len;

	if (rem == 1 && s[0] == OCPB_PIFO_SUMMARY_EMPTY_MARKER) {
		out->pifo_empty = true;
		out->code_count = 0;
		out->region_count = 0;
		out->phase_count = 0;
		out->has_battery_type = false;
		out->battery_type[0] = '\0';
		return 0;
	}

	while (rem > 0) {
		char prefix = s[0];
		int ret;

		if (!ocpb_is_valid_summary_prefix(prefix))
			return -EINVAL;

		s++;
		rem--;
		if (rem == 0)
			return -EINVAL;

		if (prefix == OCPB_PIFO_SUMMARY_BATTERY_TYPE_PREFIX)
			ret = ocpb_parse_battery_field(&s, &rem, out);
		else
			ret = ocpb_parse_numeric_field(prefix, &s, &rem, out);
		if (ret)
			return ret;

		if (rem == 0)
			break;
	}

	out->pifo_empty = false;
	return 0;
}

/**
 * ocpb_parse_manifest_line() - parse one manifest line into a candidate struct
 * @line:     manifest line text (may contain NUL-terminated or raw buffer)
 * @line_len: length of @line
 * @out:      destination struct, zeroed by caller
 *
 * Manifest line format: <ocpb_relative_name>|<PIFO_summary>
 * Lines without '|' are invalid (SCAN-03: no legacy format compat).
 *
 * Returns 0 on success, -EINVAL on malformed input.
 */
int ocpb_parse_manifest_line(const char *line, size_t line_len,
			    struct ocpb_manifest_candidate *out)
{
	const char *sep;
	size_t name_len, summary_len;

	if (line_len == 0)
		return -EINVAL;

	/* Find the first '|' separator — separates filename from PIFO summary. */
	sep = memchr(line, OCPB_MANIFEST_LINE_SEPARATOR, line_len);
	if (!sep)
		return -EINVAL; /* SCAN-03: no legacy compat */

	name_len = (size_t)(sep - line);
	if (name_len == 0 || name_len >= OPLUS_OCPB_FW_NAME_MAX)
		return -EINVAL;

	memmove(out->name, line, name_len);
	out->name[name_len] = '\0';

	summary_len = line_len - name_len - 1; /* skip '|' */
	if (summary_len == 0)
		return -EINVAL;
	if (summary_len >= OCPB_PIFO_SUMMARY_MAX_LEN)
		return -EINVAL;

	memmove(out->pifo_summary_raw, sep + 1, summary_len);
	out->pifo_summary_raw[summary_len] = '\0';

	/* Parse PIFO summary into structured data. */
	if (ocpb_parse_pifo_summary(sep + 1, summary_len, &out->summary))
		return -EINVAL;

	out->total_score = 0;
	out->battery_type_score = 0;
	out->excluded = false;
	out->selected = false;
	return 0;
}

/**
 * ocpb_score_code() - compute code sub-score
 *
 * Returns 0 on success, -ENOENT if device code not in list.
 */
static int ocpb_score_code(const struct ocpb_pifo_summary *summary,
			   const struct ocpb_device_identity *dev_id,
			   struct ocpb_manifest_candidate *out)
{
	if (!ocpb_u32_in_list(dev_id->project_code, summary->codes,
			      summary->code_count)) {
		out->excluded = true;
		return -ENOENT;
	}

	out->code_score = (summary->code_count == 1)
			  ? OCPB_PIFO_SCORE_CODE_UNIQUE
			  : OCPB_PIFO_SCORE_CODE_NONUNIQUE;
	return 0;
}

/**
 * ocpb_score_region() - compute region sub-score
 *
 * Returns 0 on success, -ENOENT if region mismatch.
 */
static int ocpb_score_region(const struct ocpb_pifo_summary *summary,
			     const struct ocpb_device_identity *dev_id,
			     struct ocpb_manifest_candidate *out)
{
	if (summary->region_count == 0) {
		out->region_score = OCPB_PIFO_SCORE_REGION_UNCONSTRAINED;
		return 0;
	}

	if (!ocpb_u8_in_list(dev_id->region, summary->regions,
			     summary->region_count)) {
		out->excluded = true;
		return -ENOENT;
	}

	out->region_score = (summary->region_count == 1)
			    ? OCPB_PIFO_SCORE_REGION_UNIQUE
			    : OCPB_PIFO_SCORE_REGION_NONUNIQUE;
	return 0;
}

/**
 * ocpb_score_phase() - compute phase sub-score
 *
 * Returns 0 on success, -ENOENT if phase mismatch.
 */
static int ocpb_score_phase(const struct ocpb_pifo_summary *summary,
			    const struct ocpb_device_identity *dev_id,
			    struct ocpb_manifest_candidate *out)
{
	if (summary->phase_count == 0) {
		out->phase_score = OCPB_PIFO_SCORE_PHASE_UNCONSTRAINED;
		return 0;
	}

	if (!ocpb_u8_in_list(dev_id->phase, summary->phases,
			     summary->phase_count)) {
		out->excluded = true;
		return -ENOENT;
	}

	out->phase_score = (summary->phase_count == 1)
			   ? OCPB_PIFO_SCORE_PHASE_UNIQUE
			   : OCPB_PIFO_SCORE_PHASE_NONUNIQUE;
	return 0;
}

/**
 * ocpb_score_battery_type() - compute battery_type sub-score
 *
 * Returns 0 on success, -ENOENT if mismatch or device lacks info.
 */
static int ocpb_score_battery_type(const struct ocpb_pifo_summary *summary,
				   const struct ocpb_device_identity *dev_id,
				   struct ocpb_manifest_candidate *out)
{
	if (!summary->has_battery_type) {
		out->battery_type_score = OCPB_PIFO_SCORE_BATTERY_TYPE_UNCONSTRAINED;
		return 0;
	}

	if (dev_id->has_battery_type &&
	    strncmp(dev_id->battery_type, summary->battery_type,
		    OPLUS_OCPB_BATTERY_TYPE_LEN + 1) == 0) {
		out->battery_type_score = OCPB_PIFO_SCORE_BATTERY_TYPE_UNIQUE;
		return 0;
	}

	/* PIFO requires battery_type but device can't verify or mismatch. */
	out->excluded = true;
	return -ENOENT;
}

/**
 * ocpb_pifo_score_manifest() - compute x2 integer score for a manifest candidate
 * @summary: parsed PIFO compact short-form from manifest
 * @dev_id:  current device identity (project_code, region, phase, battery_type)
 * @out:     candidate struct with summary already filled; score fields written
 *
 * Scoring algorithm (SCORE-01, x2 integer):
 *   - pifo_empty -> total_score=0, all sub-scores=0 (P3, lowest priority)
 *   - code not in list -> excluded=true, return -ENOENT
 *   - code in list: unique(code_count==1) -> 6, non-unique -> 4
 *   - region: unconstrained(count==0) -> 0; unique+match -> 4; non-unique+match -> 2;
 *             mismatch -> excluded=true, return -ENOENT
 *   - phase: unconstrained(count==0) -> 0; unique+match -> 2; non-unique+match -> 1;
 *            mismatch -> excluded=true, return -ENOENT
 *   - battery_type: unconstrained(no B field) -> 0; exact match -> 4;
 *                   PIFO requires but device has no info -> excluded;
 *                   mismatch -> excluded=true, return -ENOENT
 *
 * Tie-breaking uses sub-score comparison (SCORE-03: code > region > phase > battery_type).
 *
 * Returns 0 on success, -ENOENT when candidate is excluded.
 */
int ocpb_pifo_score_manifest(const struct ocpb_pifo_summary *summary,
			    const struct ocpb_device_identity *dev_id,
			    struct ocpb_manifest_candidate *out)
{
	if (summary->pifo_empty) {
		out->total_score = OCPB_PIFO_SCORE_EMPTY;
		out->code_score = 0;
		out->region_score = 0;
		out->phase_score = 0;
		out->battery_type_score = 0;
		return 0;
	}

	if (ocpb_score_code(summary, dev_id, out))
		return -ENOENT;
	if (ocpb_score_region(summary, dev_id, out))
		return -ENOENT;
	if (ocpb_score_phase(summary, dev_id, out))
		return -ENOENT;
	if (ocpb_score_battery_type(summary, dev_id, out))
		return -ENOENT;

	out->total_score = out->code_score + out->region_score +
			   out->phase_score + out->battery_type_score;
	return 0;
}

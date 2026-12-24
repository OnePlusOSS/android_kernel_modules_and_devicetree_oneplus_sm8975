// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_validate.c — unified OCPS path validation with @ instance support
 *                   (PATH-SCALE-01..05, OBJ-API-01)
 *
 * Wave 4 (05-04): All path validation functions consolidated here.
 * Previous static copies in ocpb_api.c, ocpb_notify.c, and
 * ocpb_debugfs.c are replaced with extern calls to these functions.
 *
 * @ character rules (PATH-SCALE-01/02):
 *   - @ accepted ONLY in module name portion (before first dot)
 *   - @ rejected in feature and param name portions (after any dot)
 *   - Module instances: "module@1" or "module@2" (digits after @)
 *
 * Two semantic validate functions (PATH-SCALE-05):
 *   - ocpb_validate_symbolic_path: any depth path ("m.f.p...")
 *   - ocpb_validate_feature_path: exactly one dot ("m.f")
 */

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/types.h>

#include "ocpb_format.h"
#include "oplus_ocpb.h"

/**
 * ocpb_path_char_ok() - check if a character is valid in an OCPS path
 * @c: character to check
 *
 * Accepts: alphanumeric [A-Za-z0-9], '.', '_', '-', '@'.
 * The '@' character is accepted for module instance notation (PATH-SCALE-01).
 *
 * Returns 1 if valid, 0 if invalid.
 */
int ocpb_path_char_ok(char c)
{
	return (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' ||
	       c == '@' ||
	       (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/**
 * ocpb_validate_path_chars() - validate that all characters in a path are legal
 * @path: NUL-terminated path string
 *
 * Checks: path not NULL, not empty, not longer than OCPB_MAX_PATH,
 * and every character passes ocpb_path_char_ok().
 *
 * Returns 0 on success, -EINVAL on any violation.
 */
int ocpb_validate_path_chars(const char *path)
{
	size_t len;
	size_t i;

	if (!path)
		return -EINVAL;

	len = strlen(path);
	if (len == 0 || len > OCPB_MAX_PATH)
		return -EINVAL;

	for (i = 0; i < len; i++) {
		if (!ocpb_path_char_ok(path[i]))
			return -EINVAL;
	}
	return 0;
}

/*
 * ocpb_at_in_module_only() - verify @ appears only before the first dot
 *
 * PATH-SCALE-02: @ is rejected in feature/param portions (after any dot).
 * Returns 0 if valid, -EINVAL if @ appears after a dot.
 */
static int ocpb_at_in_module_only(const char *path)
{
	size_t i;
	bool past_dot = false;

	for (i = 0; path[i] != '\0'; i++) {
		if (path[i] == '.')
			past_dot = true;
		else if (path[i] == '@' && past_dot)
			return -EINVAL;
	}
	return 0;
}

/*
 * ocpb_no_invalid_dots() - reject leading, trailing, and consecutive dots
 *
 * Returns 0 if valid, -EINVAL on any violation.
 */
static int ocpb_no_invalid_dots(const char *path)
{
	size_t len = strlen(path);
	size_t i;

	if (path[0] == '.' || path[len - 1] == '.')
		return -EINVAL;

	for (i = 0; i + 1 < len; i++) {
		if (path[i] == '.' && path[i + 1] == '.')
			return -EINVAL;
	}

	return 0;
}

/**
 * ocpb_validate_symbolic_path() - validate a path of any depth (PATH-SCALE-05)
 * @path: NUL-terminated path string (e.g. "module@1.feature.param")
 *
 * Validates:
 *   - All characters legal (ocpb_validate_path_chars)
 *   - No leading, trailing, or consecutive dots
 *   - @ character only in module name portion (before first dot)
 *
 * Accepts any depth: "module.feature", "module.feature.param", etc.
 * This is the "any depth" variant for general symbolic path usage.
 *
 * Returns 0 on success, -EINVAL on any violation.
 */
int ocpb_validate_symbolic_path(const char *path)
{
	if (!path)
		return -EINVAL;

	if (ocpb_validate_path_chars(path))
		return -EINVAL;

	if (ocpb_no_invalid_dots(path))
		return -EINVAL;

	if (ocpb_at_in_module_only(path))
		return -EINVAL;

	return 0;
}

/**
 * ocpb_validate_feature_path() - validate a feature path with exactly one dot (PATH-SCALE-05)
 * @path: NUL-terminated path string (e.g. "module@1.feature")
 *
 * Validates:
 *   - All characters legal (ocpb_validate_path_chars)
 *   - No leading, trailing, or consecutive dots
 *   - Exactly one dot (module.feature format)
 *   - @ character only in module name portion (before the dot)
 *
 * This is the "exactly one dot" variant used by lock/unlock/register
 * operations where only "module.feature" is accepted.
 *
 * Returns 0 on success, -EINVAL on any violation.
 */
int ocpb_validate_feature_path(const char *path)
{
	size_t len;
	size_t i;
	int dot_count = 0;

	if (!path)
		return -EINVAL;

	if (ocpb_validate_path_chars(path))
		return -EINVAL;

	if (ocpb_no_invalid_dots(path))
		return -EINVAL;

	len = strlen(path);
	for (i = 0; i < len; i++) {
		if (path[i] == '.')
			dot_count++;
	}

	/* feature_path must be exactly "module.feature" */
	if (dot_count != 1)
		return -EINVAL;

	if (ocpb_at_in_module_only(path))
		return -EINVAL;

	return 0;
}

/**
 * ocpb_validate_module_name() - validate a module name (PATH-SCALE-04)
 * @module: NUL-terminated module name string (e.g. "ufcs", "ufcs@1")
 *
 * Validates:
 *   - Not NULL, not empty, not longer than OCPB_MAX_MODULE_NAME
 *   - No dots (module names never contain dots)
 *   - All characters legal (alphanumeric, '_', '-', '@')
 *
 * Returns 0 on success, -EINVAL on any violation.
 */
int ocpb_validate_module_name(const char *module)
{
	size_t len;
	size_t i;

	if (!module)
		return -EINVAL;

	len = strlen(module);
	if (len == 0 || len > OCPB_MAX_MODULE_NAME)
		return -EINVAL;

	if (strchr(module, '.'))
		return -EINVAL;

	for (i = 0; i < len; i++) {
		if (!ocpb_path_char_ok(module[i]))
			return -EINVAL;
	}
	return 0;
}

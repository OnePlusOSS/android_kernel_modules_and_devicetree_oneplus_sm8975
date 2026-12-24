// SPDX-License-Identifier: GPL-2.0-only
/*
 * ocpb_rsa_pkcs1_sha256.c — RSA PKCS#1 v1.5 + SHA-256 OCPB signature verification
 *
 * Trust decisions:
 *   SIG-01: fail-closed — verification errors return -EKEYREJECTED
 *   SIG-02: CONFIG_OPLUS_OCPB_RSA_VERIFY_BYPASS skips verify (ENG builds only)
 *   SIG-03: public keys compiled into read-only data (DER SubjectPublicKeyInfo)
 *   SIG-04: caller (ocpb_parse.c) must invoke before PIFO / table parsing
 */

#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/types.h>
#include <linux/version.h>
#include <linux/byteorder/generic.h>
#include <linux/crypto.h>
#include <linux/overflow.h>
#include <crypto/hash.h>
#include <crypto/public_key.h>
#include <crypto/sha2.h>

#include "oplus_ocpb.h"
#include "ocpb_format.h"

#define OCPB_RSA2048_MODBYTES	256U
#define OCPB_RSA2048_SIG_TOTAL	(OCPB_SIG_RSA_PREFIX_LEN + OCPB_RSA2048_MODBYTES)

#if !defined(CONFIG_OPLUS_OCPB_RSA_VERIFY_BYPASS)
/*
 * RSA-2048 public key for key_id == 0 (PKCS#1 RSAPublicKey DER, RFC 8017).
 *
 * From PEM: openssl rsa -pubin -in ~/ocpb_rsa_verifying.pem -RSAPublicKey_out -outform DER
 */
static const u8 ocpb_rsa_pubkey_der_id0[] = {
	0x30, 0x82, 0x01, 0x0a, 0x02, 0x82, 0x01, 0x01, 0x00, 0xc8, 0x25, 0x5a,
	0x51, 0xd9, 0xd8, 0x3e, 0xfe, 0xcb, 0x5b, 0x23, 0xb4, 0xe8, 0x86, 0x74,
	0x1d, 0x5e, 0x3e, 0x2f, 0x42, 0x98, 0xac, 0x45, 0xb6, 0x00, 0x95, 0x42,
	0xa7, 0xc3, 0x86, 0x30, 0x24, 0x64, 0xba, 0x60, 0x58, 0xc4, 0xbe, 0xcf,
	0xe1, 0xa5, 0x04, 0x01, 0xc4, 0x8b, 0x33, 0x47, 0x8f, 0xa8, 0x51, 0xbd,
	0x35, 0xc2, 0xc5, 0x19, 0x12, 0x22, 0x4a, 0xc2, 0x21, 0x27, 0xa7, 0x99,
	0xc9, 0x90, 0xb4, 0xf7, 0x1a, 0x66, 0x77, 0x5e, 0x3f, 0x4c, 0xbe, 0xa3,
	0x1a, 0x2f, 0x44, 0x3b, 0xef, 0x97, 0x00, 0xee, 0xe5, 0xa2, 0xe4, 0x6f,
	0x7d, 0x99, 0xc2, 0x51, 0xd9, 0xca, 0xb4, 0xb8, 0x68, 0x5a, 0xc9, 0xef,
	0x05, 0x70, 0xb5, 0x75, 0x12, 0x06, 0x01, 0xdd, 0x81, 0x89, 0xd0, 0xc0,
	0x51, 0x03, 0x54, 0xf5, 0x4f, 0x3b, 0x6e, 0x34, 0xb4, 0x26, 0x2c, 0x56,
	0xae, 0x0f, 0x12, 0x8d, 0xa1, 0x7c, 0x60, 0xf3, 0x07, 0xad, 0xc1, 0x41,
	0xcf, 0xe0, 0x92, 0x3a, 0x98, 0x45, 0xcd, 0xe8, 0xcc, 0xbe, 0x9f, 0x68,
	0x8f, 0xd0, 0x0c, 0x3a, 0x9e, 0x1c, 0x72, 0xaa, 0xad, 0x44, 0x03, 0x21,
	0xda, 0x55, 0x52, 0xa4, 0x9f, 0xd9, 0xf0, 0xa8, 0x5a, 0x07, 0x7f, 0xfd,
	0x24, 0xa3, 0xe7, 0x94, 0x51, 0xdd, 0x8a, 0xf7, 0xa7, 0x98, 0x14, 0x0f,
	0x11, 0x3c, 0x81, 0x5a, 0xac, 0xf9, 0xa0, 0x23, 0x66, 0xe1, 0xc9, 0x67,
	0xd7, 0x8c, 0xa0, 0x6b, 0x48, 0x91, 0x3d, 0x15, 0x36, 0xea, 0x4a, 0xc0,
	0xed, 0x3e, 0x4f, 0xb5, 0x49, 0x71, 0xe5, 0x1a, 0x8f, 0x7e, 0x12, 0x9c,
	0x02, 0x27, 0x8c, 0xce, 0xf4, 0xeb, 0x6a, 0x1a, 0xf9, 0x94, 0x0e, 0x57,
	0x5e, 0x1f, 0x0a, 0x08, 0x09, 0x4d, 0xfe, 0x33, 0xeb, 0x4a, 0x91, 0x38,
	0x04, 0x2d, 0x2d, 0x72, 0x1e, 0xdb, 0x28, 0x8b, 0x1a, 0x0b, 0x3f, 0x52,
	0xf9, 0x02, 0x03, 0x01, 0x00, 0x01
};

static const u8 ocpb_rsa_pubkey_params_id0[] = { 0x05, 0x00 };

struct ocpb_rsa_pubkey_entry {
	const u8 *der;
	size_t der_len;
	const u8 *params;
	size_t params_len;
	unsigned int mod_bytes;
	struct public_key pkey;
};

static struct ocpb_rsa_pubkey_entry ocpb_rsa_pubkey_table[] = {
	{
		.der = ocpb_rsa_pubkey_der_id0,
		.der_len = sizeof(ocpb_rsa_pubkey_der_id0),
		.params = ocpb_rsa_pubkey_params_id0,
		.params_len = sizeof(ocpb_rsa_pubkey_params_id0),
		.mod_bytes = OCPB_RSA2048_MODBYTES,
		.pkey = {
			.key = (void *)ocpb_rsa_pubkey_der_id0,
			.keylen = sizeof(ocpb_rsa_pubkey_der_id0),
			.algo = OID_rsaEncryption,
			.params = (void *)ocpb_rsa_pubkey_params_id0,
			.paramlen = sizeof(ocpb_rsa_pubkey_params_id0),
			.key_is_private = false,
			.pkey_algo = "rsa",
		},
	},
};

static const u32 ocpb_rsa_pubkey_count =
	(u32)ARRAY_SIZE(ocpb_rsa_pubkey_table);
#endif /* !CONFIG_OPLUS_OCPB_RSA_VERIFY_BYPASS */

/**
 * ocpb_validate_rsa_sig_region() - validate RSA signature region layout and key
 * @buf:        raw firmware buffer
 * @sig_offset: signature region offset
 * @sig_size:   signature region size
 * @key_id:     output — resolved key_id from the signature prefix
 *
 * Checks: non-NULL buf, non-zero sig_offset, minimum sig_size, overflow,
 *         RSA modulus length, key_id existence, and modulus/key match.
 *
 * Returns 0 on success, -EINVAL on malformed region, -ENOKEY on unknown key_id.
 */
static int ocpb_validate_rsa_sig_region(const u8 *buf, u32 sig_offset,
					u32 sig_size, u32 *key_id)
{
	unsigned int rsa_siglen;
	u64 sig_end;

	if (!buf || sig_offset == 0 || sig_size < OCPB_RSA2048_SIG_TOTAL) {
		pr_err("oplus_ocpb: invalid RSA signature region (off=%u size=%u)\n",
		       sig_offset, sig_size);
		return -EINVAL;
	}
	if (check_add_overflow((u64)sig_offset, (u64)sig_size, &sig_end)) {
		pr_err("oplus_ocpb: RSA sig region overflow (off=%u size=%u)\n",
		       sig_offset, sig_size);
		return -EINVAL;
	}

	rsa_siglen = sig_size - OCPB_SIG_RSA_PREFIX_LEN;
	if (rsa_siglen != OCPB_RSA2048_MODBYTES) {
		pr_err("oplus_ocpb: RSA modulus length %u not supported\n",
		       rsa_siglen);
		return -EINVAL;
	}

	*key_id = le32_to_cpu(*(__le32 *)(buf + sig_offset));
	if (*key_id >= ocpb_rsa_pubkey_count) {
		pr_err("oplus_ocpb: RSA key_id %u not found (count=%u)\n",
		       *key_id, ocpb_rsa_pubkey_count);
		return -ENOKEY;
	}
	if (rsa_siglen != ocpb_rsa_pubkey_table[*key_id].mod_bytes) {
		pr_err("oplus_ocpb: RSA sig_size mismatch for key_id %u\n", *key_id);
		return -EINVAL;
	}

	return 0;
}

/**
 * ocpb_rsa_compute_sha256() - compute SHA256 digest of firmware buffer
 * @buf:        raw firmware buffer
 * @sig_offset: end of signed message; digest covers [0, sig_offset)
 * @digest:     output — SHA256_DIGEST_SIZE bytes
 *
 * Returns 0 on success, -EKEYREJECTED on any failure.
 */
static int ocpb_rsa_compute_sha256(const u8 *buf, u32 sig_offset, u8 *digest)
{
	struct crypto_shash *hash_tfm;
	int ret;

	hash_tfm = crypto_alloc_shash("sha256", 0, 0);
	if (IS_ERR(hash_tfm)) {
		pr_err("oplus_ocpb: crypto_alloc_shash(sha256) failed (%ld)\n",
		       PTR_ERR(hash_tfm));
		return -EKEYREJECTED;
	}

	ret = crypto_shash_tfm_digest(hash_tfm, buf, sig_offset, digest);
	if (ret) {
		pr_err("oplus_ocpb: sha256 digest failed: %d\n", ret);
		ret = -EKEYREJECTED;
	}
	crypto_free_shash(hash_tfm);
	return ret;
}

/**
 * ocpb_rsa_verify_signature() - RSA verify via public_key_verify_signature
 * @buf:        raw firmware buffer
 * @sig_offset: signature region offset
 * @sig_size:   total signature region bytes
 * @key_id:     key selector resolved by ocpb_validate_rsa_sig_region()
 * @digest:     SHA256 digest (SHA256_DIGEST_SIZE bytes)
 *
 * Uses public_key_verify_signature() which internally dispatches to the
 * correct crypto API (akcipher on older kernels, sig on 6.18+).
 * Returns 0 on success, -EKEYREJECTED on any crypto/verify failure.
 */
static int ocpb_rsa_verify_signature(const u8 *buf, u32 sig_offset,
				     u32 sig_size, u32 key_id,
				     const u8 *digest)
{
	struct public_key_signature sig;
	unsigned int rsa_siglen;
	int ret;

	rsa_siglen = sig_size - OCPB_SIG_RSA_PREFIX_LEN;

	memset(&sig, 0, sizeof(sig));
	sig.s = (u8 *)buf + sig_offset + OCPB_SIG_RSA_PREFIX_LEN;
	sig.s_size = rsa_siglen;
	sig.digest = (u8 *)digest;
	sig.digest_size = SHA256_DIGEST_SIZE;
	sig.pkey_algo = "rsa";
	sig.hash_algo = "sha256";
	sig.encoding = "pkcs1";

	ret = public_key_verify_signature(&ocpb_rsa_pubkey_table[key_id].pkey,
					  &sig);
	if (ret) {
		pr_err("oplus_ocpb: RSA signature verification failed (key_id=%u, ret=%d)\n",
		       key_id, ret);
		return -EKEYREJECTED;
	}

	return 0;
}

/**
 * ocpb_rsa_verify_digest_and_check() - SHA256 digest + RSA verify
 * @buf:        raw firmware buffer
 * @sig_offset: end of signed message; digest covers [0, sig_offset)
 * @sig_size:   total signature region bytes
 * @key_id:     key selector resolved by ocpb_validate_rsa_sig_region()
 *
 * Returns 0 on success, -EKEYREJECTED on any crypto/verify failure.
 */
static int ocpb_rsa_verify_digest_and_check(const u8 *buf, u32 sig_offset,
					    u32 sig_size, u32 key_id)
{
	u8 digest[SHA256_DIGEST_SIZE];
	int ret;

	ret = ocpb_rsa_compute_sha256(buf, sig_offset, digest);
	if (ret)
		return ret;

	return ocpb_rsa_verify_signature(buf, sig_offset, sig_size, key_id, digest);
}

int ocpb_verify_rsa_pkcs1_sha256(const u8 *buf, u32 sig_offset, u32 sig_size)
{
#ifdef CONFIG_OPLUS_OCPB_RSA_VERIFY_BYPASS
	pr_err("oplus_ocpb: RSA verify bypass active — ENG build only! (SIG-02)\n");
	WARN_ONCE(1, "oplus_ocpb: RSA verify bypass should NEVER be enabled in production");
	return 0;
#else
	u32 key_id;
	int ret;

	ret = ocpb_validate_rsa_sig_region(buf, sig_offset, sig_size, &key_id);
	if (ret)
		return ret;

	return ocpb_rsa_verify_digest_and_check(buf, sig_offset, sig_size,
						key_id);
#endif /* CONFIG_OPLUS_OCPB_RSA_VERIFY_BYPASS */
}

// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Direct zram zcomp backend: "zstdn_o"
 *
 * Keep the externally visible algorithm name as "zstdn_o", but bypass the
 * Crypto acomp wrapper and call the vendor zstd implementation directly.
 * Match backend_zstd's feature set, including dictionary support.
 */

#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>

#include "../zstd_o/include/zstd.h"

#include "backend_zstdn_o.h"

struct zstdn_o_ctx {
	zstd_cctx *cctx;
	zstd_dctx *dctx;
	void *cctx_mem;
	void *dctx_mem;
};

struct zstdn_o_params {
	zstd_custom_mem custom_mem;
	zstd_cdict *cdict;
	zstd_ddict *ddict;
	zstd_parameters cprm;
};

static void *zstdn_o_custom_alloc(void *opaque, size_t size)
{
	return kvzalloc(size, GFP_NOIO | __GFP_NOWARN);
}

static void zstdn_o_custom_free(void *opaque, void *address)
{
	kvfree(address);
}

static void zstdn_o_release_params(struct zcomp_params *params)
{
	struct zstdn_o_params *zp = params->drv_data;

	params->drv_data = NULL;
	if (!zp)
		return;

	zstd_free_cdict(zp->cdict);
	zstd_free_ddict(zp->ddict);
	kfree(zp);
}

static int zstdn_o_setup_params(struct zcomp_params *params)
{
	zstd_compression_parameters prm;
	struct zstdn_o_params *zp;

	zp = kzalloc(sizeof(*zp), GFP_KERNEL);
	if (!zp)
		return -ENOMEM;

	params->drv_data = zp;
	if (params->level == ZCOMP_PARAM_NOT_SET)
		params->level = zstd_default_clevel();

	zp->cprm = zstd_get_params(params->level, PAGE_SIZE);
	zp->custom_mem.customAlloc = zstdn_o_custom_alloc;
	zp->custom_mem.customFree = zstdn_o_custom_free;

	if (!params->dict_sz)
		return 0;

	prm = zstd_get_cparams(params->level, PAGE_SIZE, params->dict_sz);

	zp->cdict = zstd_create_cdict_byreference(params->dict,
						  params->dict_sz,
						  prm,
						  zp->custom_mem);
	if (!zp->cdict)
		goto error;

	zp->ddict = zstd_create_ddict_byreference(params->dict,
						  params->dict_sz,
						  zp->custom_mem);
	if (!zp->ddict)
		goto error;

	return 0;

error:
	zstdn_o_release_params(params);
	return -EINVAL;
}

static void zstdn_o_destroy(struct zcomp_ctx *ctx)
{
	struct zstdn_o_ctx *zctx = ctx->context;

	if (!zctx)
		return;

	if (zctx->cctx_mem)
		vfree(zctx->cctx_mem);
	else
		zstd_free_cctx(zctx->cctx);

	if (zctx->dctx_mem)
		vfree(zctx->dctx_mem);
	else
		zstd_free_dctx(zctx->dctx);
	kfree(zctx);
	ctx->context = NULL;
}

static int zstdn_o_create(struct zcomp_params *params, struct zcomp_ctx *ctx)
{
	struct zstdn_o_ctx *zctx;
	zstd_parameters prm;
	size_t sz;

	zctx = kzalloc(sizeof(*zctx), GFP_KERNEL);
	if (!zctx)
		return -ENOMEM;

	ctx->context = zctx;

	if (params->dict_sz == 0) {
		prm = zstd_get_params(params->level, PAGE_SIZE);
		sz = zstd_cctx_workspace_bound(&prm.cParams);
		zctx->cctx_mem = vzalloc(sz);
		if (!zctx->cctx_mem)
			goto error;

		zctx->cctx = zstd_init_cctx(zctx->cctx_mem, sz);
		if (!zctx->cctx)
			goto error;

		sz = zstd_dctx_workspace_bound();
		zctx->dctx_mem = vzalloc(sz);
		if (!zctx->dctx_mem)
			goto error;

		zctx->dctx = zstd_init_dctx(zctx->dctx_mem, sz);
		if (!zctx->dctx)
			goto error;
	} else {
		struct zstdn_o_params *zp = params->drv_data;
		zctx->cctx = zstd_create_cctx_advanced(zp->custom_mem);
		if (!zctx->cctx)
			goto error;

		zctx->dctx = zstd_create_dctx_advanced(zp->custom_mem);
		if (!zctx->dctx)
			goto error;
	}

	return 0;

error:
	zstdn_o_release_params(params);
	zstdn_o_destroy(ctx);
	return -EINVAL;
}

static int zstdn_o_compress(struct zcomp_params *params, struct zcomp_ctx *ctx,
			    struct zcomp_req *req)
{
	struct zstdn_o_params *zp = params->drv_data;
	struct zstdn_o_ctx *zctx = ctx->context;
	size_t ret;

	if (params->dict_sz == 0)
		ret = zstd_compress_cctx(zctx->cctx, req->dst, req->dst_len,
					 req->src, req->src_len, &zp->cprm);
	else
		ret = zstd_compress_using_cdict(zctx->cctx, req->dst,
						req->dst_len, req->src,
						req->src_len, zp->cdict);
	if (zstd_is_error(ret))
		return -EINVAL;

	req->dst_len = ret;
	return 0;
}

static int zstdn_o_decompress(struct zcomp_params *params,
			      struct zcomp_ctx *ctx,
			      struct zcomp_req *req)
{
	struct zstdn_o_params *zp = params->drv_data;
	struct zstdn_o_ctx *zctx = ctx->context;
	size_t ret;

	if (params->dict_sz == 0)
		ret = zstd_decompress_dctx(zctx->dctx, req->dst, req->dst_len,
					   req->src, req->src_len);
	else
		ret = zstd_decompress_using_ddict(zctx->dctx, req->dst,
						  req->dst_len, req->src,
						  req->src_len, zp->ddict);
	if (zstd_is_error(ret))
		return -EINVAL;

	return 0;
}

const struct zcomp_ops backend_zstdn_o = {
	.compress	= zstdn_o_compress,
	.decompress	= zstdn_o_decompress,
	.create_ctx	= zstdn_o_create,
	.destroy_ctx	= zstdn_o_destroy,
	.setup_params	= zstdn_o_setup_params,
	.release_params	= zstdn_o_release_params,
	.name		= "zstdn_o",
};

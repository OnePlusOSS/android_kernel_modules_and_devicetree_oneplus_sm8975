// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2020-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#define pr_fmt(fmt) "mmrm_test: " fmt

#include <linux/slab.h>
#include <linux/clk.h>
#include <soc/qcom/crm.h>

#include "mmrm_test_internal.h"
#include <linux/string.h>

#define MMRM_TEST_MAX_CLK_CLIENTS 30
#define MMRM_TEST_NUM_CASES 3

enum mmrm_test_result {
	TEST_MMRM_SUCCESS = 0,
	TEST_MMRM_FAIL_REGISTER,
	TEST_MMRM_FAIL_SETVALUE,
	TEST_MMRM_FAIL_CLKGET,
};

struct mmrm_test_clk_client {
	struct mmrm_clk_client_desc clk_client_desc;
	unsigned long clk_rate[MMRM_TEST_VDD_LEVEL_MAX];
	struct mmrm_client *client;
};

static int test_mmrm_client_callback(struct mmrm_client_notifier_data *notifier_data)
{
	// TODO: Test callback here
	return 0;
}

static const char *mmrm_vdd_level_to_str(int vdd_level)
{
	switch (vdd_level) {
	case MMRM_TEST_VDD_LEVEL_LOW_SVS_D2: return "MMRM_TEST_VDD_LEVEL_LOW_SVS_D2";
	case MMRM_TEST_VDD_LEVEL_LOW_SVS_D1: return "MMRM_TEST_VDD_LEVEL_LOW_SVS_D1";
	case MMRM_TEST_VDD_LEVEL_LOW_SVS:    return "MMRM_TEST_VDD_LEVEL_LOW_SVS";
	case MMRM_TEST_VDD_LEVEL_SVS:        return "MMRM_TEST_VDD_LEVEL_SVS";
	case MMRM_TEST_VDD_LEVEL_SVS_L1:     return "MMRM_TEST_VDD_LEVEL_SVS_L1";
	case MMRM_TEST_VDD_LEVEL_NOM:        return "MMRM_TEST_VDD_LEVEL_NOM";
	case MMRM_TEST_VDD_LEVEL_NOM_L1:     return "MMRM_TEST_VDD_LEVEL_NOM_L1";
	case MMRM_TEST_VDD_LEVEL_TURBO:      return "MMRM_TEST_VDD_LEVEL_TURBO";
	case MMRM_TEST_VDD_LEVEL_TURBO_L0:   return "MMRM_TEST_VDD_LEVEL_TURBO_L0";
	case MMRM_TEST_VDD_LEVEL_TURBO_L1:   return "MMRM_TEST_VDD_LEVEL_TURBO_L1";
	case MMRM_TEST_VDD_LEVEL_TURBO_L3:   return "MMRM_TEST_VDD_LEVEL_TURBO_L3";
	default:                             return "UNKNOWN";
	}
}

static struct mmrm_client *test_mmrm_client_register(struct mmrm_client_desc *desc)
{
	struct mmrm_client *client;

	if (!desc) {
		pr_info("%s: Invalid input\n", __func__);
		return NULL;
	}

	pr_info("%s: domain(%d) cid(%d) name(%s) type(%d) pri(%d) pvt(%p) "
		"notifier(%p)\n",
		__func__,
		desc->client_info.desc.client_domain,
		desc->client_info.desc.client_id,
		desc->client_info.desc.name,
		desc->client_type,
		desc->priority,
		desc->pvt_data,
		desc->notifier_callback_fn);

	pr_info("%s: Registering mmrm client %s\n", __func__, desc->client_info.desc.name);
	client = mmrm_client_register(desc);
	if (client == NULL) {
		pr_info("%s: Failed to register mmrm client %s\n",
			__func__,
			desc->client_info.desc.name);
		return NULL;
	}
	pr_info("%s: cuid(%d)\n", __func__, client->client_uid);
	return client;
}

static int test_mmrm_client_deregister(struct mmrm_client *client)
{
	int rc;

	if (!client) {
		pr_info("%s: Invalid input\n", __func__);
		return -EINVAL;
	}

	pr_info("%s: cuid(%d) Deregistering mmrm client\n", __func__, client->client_uid);
	rc = mmrm_client_deregister(client);
	if (rc != 0) {
		pr_info("%s: cuid(%d) Failed to deregister mmrm client with %d\n",
			__func__,
			client->client_uid,
			rc);
		return rc;
	}
	return rc;
}

static int test_mmrm_client_set_value(
	struct mmrm_client *client, struct mmrm_client_data *client_data, unsigned long val)
{
	int rc;

	if (!client || !client_data) {
		pr_info("%s: Invalid input\n", __func__);
		return -EINVAL;
	}

	pr_info("%s: cuid(%d) Setting value(%lu) for mmrm client\n",
		__func__,
		client->client_uid,
		val);
	rc = mmrm_client_set_value(client, client_data, val);
	if (rc != 0) {
		pr_info("%s: cuid(%d) Failed to set value(%lu) for mmrm client with %d\n",
			__func__,
			client->client_uid,
			val,
			rc);
		return rc;
	}
	return rc;
}

static int test_mmrm_client_get_value(struct mmrm_client *client, struct mmrm_client_res_value *val)
{
	int rc;

	if (!client || !val) {
		pr_info("%s: Invalid input\n", __func__);
		return -EINVAL;
	}

	pr_info("%s: cuid(%d) Getting value for mmrm client\n", __func__, client->client_uid);
	rc = mmrm_client_get_value(client, val);
	if (rc != 0) {
		pr_info("%s: cuid(%d) Failed to get value for mmrm client with %d\n",
			__func__,
			client->client_uid,
			rc);
		return rc;
	}
	pr_info("%s: cuid(%d) min(%lu) cur(%lu) max(%lu)\n",
		__func__,
		client->client_uid,
		val->min,
		val->cur,
		val->max);
	return rc;
}

void test_mmrm_client(struct platform_device *pdev, int index, int count)
{
	struct clk *clk; // clk struct
	struct mmrm_client *client; // mmrm client
	struct mmrm_client_data client_data; // mmrm client data
	struct mmrm_client_res_value res_val; // mmrm get_val
	int level; // mmrm set_val
	unsigned long val; // mmrm set_val
	struct clock_rate *p_clk_res;
	struct mmrm_clk_client_desc  *clk_desc;
	struct mmrm_client_desc desc;

	int i, pass_count;
	int rc = 0, rc2 = 0;

	pr_info("%s: Running individual client tests\n", __func__);

	// Run nominal test for each individual clock source
	for (i = 0, pass_count = 0; i < count; i++) {
		// Create callback used to pass resource data to client
		struct mmrm_client_notifier_data notifier_data = {
			MMRM_CLIENT_RESOURCE_VALUE_CHANGE, // cb_type
			{{0, 0}}, // cb_data (old_val, new_val)
			NULL}; // pvt_data

		// Create client descriptor
		p_clk_res = get_nth_clock(i);
		if (p_clk_res == NULL)
			break;

		desc.client_type = MMRM_CLIENT_CLOCK;
		desc.priority = MMRM_CLIENT_PRIOR_HIGH;
		desc.pvt_data = notifier_data.pvt_data;
		desc.notifier_callback_fn = test_mmrm_client_callback;

		clk_desc = &desc.client_info.desc;
		clk_desc->client_domain = p_clk_res->domain;
		clk_desc->client_id = p_clk_res->id;
		strscpy((char *)clk_desc->name, p_clk_res->name, sizeof(clk_desc->name));

		// Get clk
		clk = clk_get(&pdev->dev, (const char *)&desc.client_info.desc.name);
		if (IS_ERR_OR_NULL(clk)) {
			pr_info("%s: Failed clk_get for %s\n",
				__func__,
				desc.client_info.desc.name);
			rc = -EINVAL;
			goto err_clk;
		}
		desc.client_info.desc.clk = clk;
		pr_info("%s: clk(%pK)\n", __func__, clk);

		// Register client
		client = test_mmrm_client_register(&desc);
		if (client == NULL) {
			rc = -EINVAL;
			goto err_register;
		}

		// Set values (Use reserve only)
		client_data = (struct mmrm_client_data){1, MMRM_CLIENT_DATA_FLAG_RESERVE_ONLY};
		for (level = 0; level < MMRM_TEST_VDD_LEVEL_MAX; level++) {
			val = p_clk_res->clk_rates[level];

			rc = test_mmrm_client_set_value(client, &client_data, val);
			if (rc != 0)
				goto err_setval;
		}

		// Get value
		rc = test_mmrm_client_get_value(client, &res_val);
		if (rc != 0)
			goto err_getval;

	err_setval:
	err_getval:

		// Reset clk rate
		test_mmrm_client_set_value(client, &client_data, 0);

		// Deregister client
		rc2 = test_mmrm_client_deregister(client);
		if (rc2 != 0)
			goto err_deregister;

	err_clk:
	err_register:
	err_deregister:

		if ((rc == 0) && (rc2 == 0))
			pass_count++;

		if (clk)
			clk_put(clk);
	}

	pr_info("%s: Finish individual client tests (pass / total): (%d / %d)\n",
		__func__, pass_count, count);
}

/*
 * Run tests (Register, Set, Get, De-register) on CRM clients
 */
void test_mmrm_crm_clients(struct platform_device *pdev, int count)
{
	struct clk *clk;
	struct mmrm_client *client;
	struct mmrm_client_data client_data;
	struct mmrm_client_res_value res_val;
	unsigned long val;
	struct clock_rate *clk_res;
	struct mmrm_clk_client_desc  *clk_desc;
	struct mmrm_client_desc desc;
	int i, j, k, level, pass_count = 0, crm_count = 0, rc = 0, rc2 = 0;
	const struct device *crm_dev;

	pr_info("%s: Running CRM client tests\n", __func__);

	// TODO get CRM device based on clock domain
	crm_dev = crm_get_device("cam_crm");
	if (IS_ERR_OR_NULL(crm_dev)) {
		pr_info("%s: crm_get_device failed for %s\n", __func__, "cam_crm");
		goto err_get_crm;
	}

	for (i = 0; i < count; i++) {
		struct mmrm_client_notifier_data notifier_data = {
			MMRM_CLIENT_RESOURCE_VALUE_CHANGE, {{0, 0}}, NULL};

		// Create client descriptor
		clk_res = get_nth_clock(i);
		if (clk_res == NULL)
			break;

		if (clk_res->hw_drv_instances == 0 || clk_res->num_pwr_states == 0)
			continue;

		crm_count++;

		desc.client_type = MMRM_CLIENT_CLOCK;
		desc.priority = MMRM_CLIENT_PRIOR_HIGH;
		desc.pvt_data = notifier_data.pvt_data;
		desc.notifier_callback_fn = test_mmrm_client_callback;

		clk_desc = &desc.client_info.desc;
		clk_desc->client_domain = clk_res->domain;
		clk_desc->client_id = clk_res->id;
		strscpy((char *)clk_desc->name, clk_res->name, sizeof(clk_desc->name));

		// Get clk
		clk = clk_get(&pdev->dev, (const char *)&desc.client_info.desc.name);
		if (IS_ERR_OR_NULL(clk)) {
			pr_info("%s: clk_get failed for %s\n",
				__func__,
				desc.client_info.desc.name);
			rc = -EINVAL;
			goto err_clk;
		}
		desc.client_info.desc.clk = clk;
		pr_info("%s: clk(%pK)\n", __func__, clk);

		/* CRM Data */
		clk_desc->hw_drv_instances = clk_res->hw_drv_instances;
		clk_desc->num_pwr_states = clk_res->num_pwr_states;
		pr_info("%s: CRM client: hw_drv_instances = %u, num_pwr_states = %u,\n",
			__func__, clk_desc->hw_drv_instances, clk_desc->num_pwr_states);

		// Register client
		client = test_mmrm_client_register(&desc);
		if (client == NULL) {
			rc = -EINVAL;
			goto err_register;
		}

		// Set values
		client_data = (struct mmrm_client_data){clk_res->num_hw_blocks, 0};
		for (level = MMRM_TEST_VDD_LEVEL_MAX - 1; level >= 0; level--) {
			val = clk_res->clk_rates[level];
			// SW Client
			client_data.drv_type = MMRM_CRM_SW_DRV;
			rc = test_mmrm_client_set_value(client, &client_data, val);
			if (rc != 0)
				goto err_setval;

			// All combinations of HW clients and power states
			client_data.drv_type = MMRM_CRM_HW_DRV;
			for (j = 0; j < clk_desc->hw_drv_instances; j++) {
				client_data.crm_drv_idx = j;
				for (k = 0; k < clk_desc->num_pwr_states; k++) {
					client_data.pwr_st = k;
					rc = test_mmrm_client_set_value(client, &client_data, val);
					if (rc != 0)
						goto err_setval;
				}

				// Push cached values to hardware channel and perform channel switch
				rc = crm_write_pwr_states(crm_dev, j);
				if (rc != 0)
					goto err_crm_write_states;
			}
		}

		// Get value
		rc = test_mmrm_client_get_value(client, &res_val);
		if (rc != 0)
			goto err_getval;

err_setval:
err_crm_write_states:
err_getval:

		// Reset clk rates
		client_data.drv_type = MMRM_CRM_HW_DRV;
		for (j = 0; j < clk_desc->hw_drv_instances; j++) {
			client_data.crm_drv_idx = j;
			for (k = 0; k < clk_desc->num_pwr_states; k++) {
				client_data.pwr_st = k;
				test_mmrm_client_set_value(client, &client_data, 0);
			}

			// Push cached values to hardware channel and perform channel switch
			crm_write_pwr_states(crm_dev, j);
		}

		// Reset clk rate
		client_data.drv_type = MMRM_CRM_SW_DRV;
		test_mmrm_client_set_value(client, &client_data, 0);

		// Get value - should be zero after resetting all SW/HW client rates
		rc2 = test_mmrm_client_get_value(client, &res_val);
		if (rc2 != 0 || res_val.cur != 0) {
			pr_info("%s: get_value: %lu\n", __func__, res_val.cur);
			rc2 = -EINVAL;
		}

		// Deregister client
		rc2 = test_mmrm_client_deregister(client);
		if (rc2 != 0)
			goto err_deregister;

err_clk:
err_register:
err_deregister:

		if ((rc == 0) && (rc2 == 0))
			pass_count++;

		if (clk)
			clk_put(clk);
	}

err_get_crm:

	pr_info("%s: Finish individual CRM client tests (pass / total): (%d / %d)\n",
		__func__, pass_count, crm_count);
}

/**
 * Test camera client start/stop with background clients at TURBO_L3
 * Validates:
 * 1. Background clients at TURBO_L3 are throttled when camera starts
 * 2. While camera is running, background clients cannot request TURBO_L3 (should be denied)
 * 3. After camera stops, background clients can successfully request TURBO_L3 again
 */
static int test_mmrm_camera_start_stop_with_clients
	(struct platform_device *pdev,
	struct mmrm_client **bg_clients,
	struct clock_rate **bg_clk_res,
	int bg_client_count,
	int vdd_level,
	bool throttle_check_equal,
	const char *camera_clk_name)
{
	struct mmrm_client *camera_client = NULL;
	struct mmrm_clk_client_desc *clk_desc;
	struct mmrm_client_res_value res_val;
	struct mmrm_client_data client_data;
	struct clock_rate *camera_clk_res;
	unsigned long rate, turbo_l3_rate;
	struct mmrm_client_desc desc;
	struct clk *clk = NULL;
	int rc = 0, i;

	camera_clk_res = find_clk_by_name(camera_clk_name);
	if (!camera_clk_res || camera_clk_res->domain != MMRM_CLIENT_DOMAIN_CAMERA) {
		pr_info("%s: Invalid camera clock %s\n", __func__, camera_clk_name);
		return -EINVAL;
	}

	/* Setup camera client descriptor */
	desc.client_type = MMRM_CLIENT_CLOCK;
	desc.priority = MMRM_CLIENT_PRIOR_HIGH;
	desc.pvt_data = NULL;
	desc.notifier_callback_fn = test_mmrm_client_callback;

	clk_desc = &desc.client_info.desc;
	clk_desc->client_domain = camera_clk_res->domain;
	clk_desc->client_id = camera_clk_res->id;
	strscpy((char *)clk_desc->name, camera_clk_res->name, sizeof(clk_desc->name));

	clk = clk_get(&pdev->dev, (const char *)&desc.client_info.desc.name);
	if (IS_ERR_OR_NULL(clk)) {
		pr_info("%s: Failed clk_get for %s\n", __func__, camera_clk_name);
		rc = -EINVAL;
		goto err_clk_get;
	}
	desc.client_info.desc.clk = clk;

	/* Register camera client */
	camera_client = test_mmrm_client_register(&desc);
	if (!camera_client) {
		pr_info("%s: Failed to register camera client for %s\n", __func__, camera_clk_name);
		rc = -EINVAL;
		goto err_register;
	}

	pr_info("%s: ===== Testing camera client %s =====\n", __func__, camera_clk_name);

	/* Start camera client (should throttle background clients at vdd_level) */
	pr_info("%s: Starting camera client %s (should throttle background clients)\n",
		__func__, camera_clk_name);
	rc = mmrm_client_start(clk_desc->client_domain, camera_client);
	if (rc != 0 && rc != -EALREADY) {
		pr_info("%s: ERROR: mmrm_client_start failed for %s with %d\n",
			__func__, camera_clk_name, rc);
		goto err_start;
	}
	pr_info("%s: SUCCESS: Camera client %s started (background clients should be throttled)\n",
		__func__, camera_clk_name);

	/* While camera is running, try to request vdd_level for background clients */
	/* MMRM driver should throttle to lower corner instead of vdd_level */
	pr_info("%s: Testing %s request while camera is running (should be throttled)\n",
		__func__, mmrm_vdd_level_to_str(vdd_level));
	client_data = (struct mmrm_client_data){1, 0};
	for (i = 0; i < bg_client_count; i++) {
		if (!bg_clients[i] && !bg_clk_res[i])
			continue;
		turbo_l3_rate = bg_clk_res[i]->clk_rates[vdd_level];
		rate = turbo_l3_rate;
		rc = test_mmrm_client_set_value(bg_clients[i], &client_data, rate);
		if (rc != 0) {
			pr_info("%s: ERROR: set_value failed for %s with rc=%d\n",
				__func__, bg_clk_res[i]->name, rc);
			goto err_test;
		}

		/* Get the actual corner level set by MMRM driver */
		rc = test_mmrm_client_get_value(bg_clients[i], &res_val);
		if (rc != 0) {
			pr_info("%s: ERROR: get_value failed for %s with rc=%d\n",
				__func__, bg_clk_res[i]->name, rc);
			goto err_test;
		}

		/*
		 * Verify that actual rate is NOT vdd_level
		 * (should be throttled to lower corner)
		 * throttle_check_equal=true (ART): exact match means not throttled
		 * throttle_check_equal=false (PEBBLE): strictly greater means not throttled
		 */
		if (throttle_check_equal ?
		    res_val.cur == turbo_l3_rate :
		    res_val.cur > turbo_l3_rate) {
			pr_info("%s: TEST FAILED: %s was allowed %s (%lu Hz) while camera running (unexpected)\n",
				__func__, bg_clk_res[i]->name,
				mmrm_vdd_level_to_str(vdd_level), res_val.cur);
			rc = -EINVAL;
			goto err_test;
		}
		pr_info("%s: TEST PASSED: %s throttled to %lu Hz (requested %lu Hz %s) while camera running\n",
			__func__, bg_clk_res[i]->name, res_val.cur,
			turbo_l3_rate, mmrm_vdd_level_to_str(vdd_level));
	}

	/* Stop camera client */
	pr_info("%s: Stopping camera client %s\n", __func__, camera_clk_name);
	rc = mmrm_client_stop(clk_desc->client_domain, camera_client);
	if (rc != 0) {
		pr_info("%s: ERROR: mmrm_client_stop failed for %s with %d\n",
			__func__, camera_clk_name, rc);
		goto err_stop;
	}
	pr_info("%s: SUCCESS: Camera client %s stopped\n", __func__, camera_clk_name);

	/* After camera stops, request vdd_level for background clients again */
	/* This should SUCCEED as camera is no longer running */
	pr_info("%s: Re-requesting %s after camera stopped (should succeed)\n",
		__func__, mmrm_vdd_level_to_str(vdd_level));
	for (i = 0; i < bg_client_count; i++) {
		if (!bg_clients[i] && !bg_clk_res[i])
			continue;
		turbo_l3_rate = bg_clk_res[i]->clk_rates[vdd_level];
		rate = turbo_l3_rate;
		rc = test_mmrm_client_set_value(bg_clients[i], &client_data, rate);
		if (rc != 0) {
			pr_info("%s: ERROR: set_value failed for %s with rc=%d\n",
				__func__, bg_clk_res[i]->name, rc);
			goto err_after_stop;
		}

		/* Get the actual corner level set by MMRM driver */
		rc = test_mmrm_client_get_value(bg_clients[i], &res_val);
		if (rc != 0) {
			pr_info("%s: ERROR: get_value failed for %s with rc=%d\n",
				__func__, bg_clk_res[i]->name, rc);
			goto err_after_stop;
		}

		/*
		 * Verify that actual rate IS vdd_level
		 * (should be granted after camera stops)
		 */
		if (res_val.cur != turbo_l3_rate) {
			pr_info("%s: TEST FAILED: %s denied %s (got %lu Hz, expected %lu Hz) after camera stopped\n",
				__func__, bg_clk_res[i]->name,
				mmrm_vdd_level_to_str(vdd_level), res_val.cur,
				turbo_l3_rate);
			rc = -EINVAL;
			goto err_after_stop;
		}
		pr_info("%s: TEST PASSED: %s granted %s (%lu Hz) after camera stopped\n",
			__func__, bg_clk_res[i]->name,
			mmrm_vdd_level_to_str(vdd_level), res_val.cur);
	}

	pr_info("%s: ===== Completed test for camera client %s =====\n\n",
		__func__, camera_clk_name);

	/* Cleanup camera client */
	test_mmrm_client_deregister(camera_client);
	clk_put(clk);
	return 0;

err_after_stop:
err_stop:
err_test:
err_start:
	test_mmrm_client_deregister(camera_client);
err_register:
	if (clk)
		clk_put(clk);
err_clk_get:
	return rc;
}

/**
 * Test mmrm_client_start and mmrm_client_stop with video clients at a given vdd_level
 */
static void test_mmrm_start_stop_with_video(struct platform_device *pdev, int count,
				     int vdd_level, bool throttle_check_equal)
{
	struct mmrm_client *video_clients[4] = {NULL, NULL, NULL, NULL};
	struct clock_rate *video_clk_res[4] = {NULL, NULL, NULL, NULL};
	static const char * const video_clk_names[] = {
		"video_cc_mvs0_clk_src",
		"video_cc_mvs0b_clk_src",
		"video_cc_mvs0c_clk_src"
	};
	int num_video_clks = ARRAY_SIZE(video_clk_names);
	int i, pass_count = 0, video_count = 0;
	struct mmrm_client_data client_data;
	struct mmrm_client_desc desc;
	struct clock_rate *p_clk_res;
	unsigned long rate;
	struct clk *clk;

	pr_info("%s: Testing mmrm_client_start/stop with video clients at %s\n",
		__func__, mmrm_vdd_level_to_str(vdd_level));

	/* Setup video clients at specified vdd_level */
	client_data = (struct mmrm_client_data){1, 0};
	for (i = 0; i < num_video_clks; i++) {
		video_clk_res[i] = find_clk_by_name(video_clk_names[i]);
		if (!video_clk_res[i])
			continue;

		desc.client_type = MMRM_CLIENT_CLOCK;
		desc.priority = MMRM_CLIENT_PRIOR_HIGH;
		desc.pvt_data = NULL;
		desc.notifier_callback_fn = test_mmrm_client_callback;
		desc.client_info.desc.client_domain = video_clk_res[i]->domain;
		desc.client_info.desc.client_id = video_clk_res[i]->id;
		strscpy((char *)desc.client_info.desc.name, video_clk_res[i]->name,
			sizeof(desc.client_info.desc.name));

		clk = clk_get(&pdev->dev, (const char *)&desc.client_info.desc.name);
		if (IS_ERR_OR_NULL(clk))
			continue;
		desc.client_info.desc.clk = clk;

		video_clients[i] = test_mmrm_client_register(&desc);
		if (video_clients[i]) {
			rate = video_clk_res[i]->clk_rates[vdd_level];
			if (test_mmrm_client_set_value(video_clients[i], &client_data, rate) == 0)
				video_count++;
		}
	}

	if (video_count == 0) {
		pr_info("%s: No video clients set to %s, cleaning up and skipping test\n",
			__func__, mmrm_vdd_level_to_str(vdd_level));
		/* Cleanup any registered clients that failed to set value */
		for (i = 0; i < num_video_clks; i++)
			if (video_clients[i])
				test_mmrm_client_deregister(video_clients[i]);
		return;
	}

	/* Test each camera client with video clients running at specified level */
	for (i = 0; i < count; i++) {
		p_clk_res = get_nth_clock(i);
		if (!p_clk_res)
			break;

		if (p_clk_res->domain != MMRM_CLIENT_DOMAIN_CAMERA)
			continue;

		if (test_mmrm_camera_start_stop_with_clients(pdev, video_clients,
							     video_clk_res, video_count,
							     vdd_level,
							     throttle_check_equal,
							     p_clk_res->name) == 0) {
			pass_count++;
		}
	}

	/* Cleanup video clients */
	for (i = 0; i < num_video_clks; i++) {
		if (video_clients[i]) {
			test_mmrm_client_set_value(video_clients[i], &client_data, 0);
			test_mmrm_client_deregister(video_clients[i]);
		}
	}

	pr_info("%s: Tests passed: %d\n", __func__, pass_count);
}

void test_mmrm_start_stop(struct platform_device *pdev, int count, int vdd_level,
			  bool throttle_check_equal)
{
	test_mmrm_start_stop_with_video(pdev, count, vdd_level, throttle_check_equal);
}

#define get_csid_id(n) (37)
#define get_ife0_id(n) (51)
#define get_ife1_id(n) (55)
#define get_ife2_id(n) (59)

// for camera ife/ipe/bps at nom
// display mdss_mdp/dp_tx0 at nom
// video/cvp at nom
// all camera +cvp at nom
// all camera +cvp + mdss_mdp at nom
// all camera + cvp +mdss_mdp +video at nom
// all camera at nom + mdp/cvp/video svsl1
// mdp at svsl1 + video at nom : voltage corner scaling

// mdp at svsl1 + video at svsl1 + cvp at svsl1 + camera at nom


// for camera ife/ipe/bps at nom
//
static test_case_info_t test_case_1[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// display mdss_mdp/dptx0 at nom
//
//
//
static test_case_info_t test_case_2[] = {
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"disp_cc_mdss_dptx0_link_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// video/cvp at nom
//
static test_case_info_t test_case_3[] = {
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// all camera +cvp at nom
//
static test_case_info_t test_case_4[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_jpeg_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_icp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};


// all camera +cvp + mdss_mdp at nom
//
static test_case_info_t test_case_5[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_jpeg_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_icp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// all camera + cvp +mdss_mdp +video at nom
//
static test_case_info_t test_case_6[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_jpeg_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_icp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// all camera at nom + mdp/cvp/video svsl1
//
static test_case_info_t test_case_7[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_jpeg_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_icp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// mdp at svsl1 + video at nom : voltage corner scaling
//
//
//
static test_case_info_t test_case_8[] = {
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

//	ife0, ife1 (lowsvs) + ipe (svs) + bps (nom) + mdp (svsl1) + eva (svsl1) + vid (svsl1)
//	ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (lowsvs) + vid (lowsvs)
//	ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (lowsvs) + vid (svs)
//	ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (nom) + vid (lowsvs)
//	ife0, ife1, ife2 (svs) + ipe (nom) + bps (nom) + sbi (svs) + mdp (svsl1) + eva (svs) + vid (lowsvs)
//	ife0, ife1 (svs) , ife2 (lowsvs) +
//	sfe0 (svs) + sfe1(svs) + ipe (nom) + bps (nom) + sbi (svs) + mdp (svsl1) + eva (lowsvs)
//	ife0, ife1 (svs) + ipe (nom) + bps (nom) + sbi (svs) + mdp (svsl1) + eva (svs) + vid (svs)
//	ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (lowsvs) + vid (lowsvs)
//	ife0, ife1 (lowsvs) + ipe (svs) + bps (nom) + mdp (svsl1) + eva (svsl1) + vid (svsl1)

static test_case_info_t test_case_11[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

//		ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (lowsvs) + vid (lowsvs)
static test_case_info_t test_case_12[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

//		ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (lowsvs) + vid (svs)
static test_case_info_t test_case_13[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};


//		ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (nom) + vid (lowsvs)
static test_case_info_t test_case_14[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

//		ife0, ife1, ife2 (svs) + ipe (nom) + bps (nom) + sbi (svs) + mdp (svsl1) + eva (svs) + vid (lowsvs)
static test_case_info_t test_case_15[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

//		ife0, ife1 (svs) , ife2 (lowsvs) + sfe0/1/2 (svs) + ipe (nom) +
//		bps (nom) + sbi (svs) + mdp (svsl1) + eva (lowsvs)
static test_case_info_t test_case_16[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

//		ife0, ife1 (svs) + ipe (nom) + bps (nom) + sbi (svs) + mdp (svsl1) + eva (svs) + vid (svs)
static test_case_info_t test_case_17[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

//		ife0, ife1 (lowsvs) + ipe (nom) + bps (nom) + sbi (lowsvs) + mdp (svsl1) + eva (lowsvs) + vid (lowsvs)
static test_case_info_t test_case_18[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// throttle display
// vid(nom) + eva (nom) +mdp (nom) + bps(nom) + ipe(nom) + sfe0/1/2/(nom) +camnoc(nom) + ife0(nom) + csid0(nom)+ ife1(nom) + csid1(nom) + ife2(lowsvs)
//
//
static test_case_info_t test_case_19[] = {
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// throttle video
// vid(nom) + eva (nom) +mdp (nom) + bps(nom) + ipe(nom) + sfe0/1/2/(nom) +camnoc(nom) + ife0(nom) + csid0(nom)+ ife1(nom) + csid1(nom) + ife2(svs)
//
//
static test_case_info_t test_case_20[] = {
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// throttle ipe
// vid(nom) + eva (nom) +mdp (nom) + bps(nom) + ipe(nom) + sfe0/1/2/(nom) +camnoc(nom) + ife0(nom) + csid0(nom)+ ife1(nom) + csid1(nom) + ife2(svs)
//
//

static test_case_info_t test_case_21[] = {
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Reinstate throttled client. Moved below clients to LOW SVS to make sufficient available power
// for throttled client to reinstate
static test_case_info_t test_case_22[] = {
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// all camera +cam_cc_csid + cvp at nom
//

static test_case_info_t test_case_9[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 0, 3},

	{"cam_cc_jpeg_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_icp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// all camera at nom + cam_cc_csid + mdp/cvp/video svsl1
//
static test_case_info_t test_case_10[] = {
	{"cam_cc_ife_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_sfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_bps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 0, 3},

	{"cam_cc_jpeg_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_axi_rt_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_icp_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},

	{"video_cc_mvs1_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"disp_cc_mdss_mdp_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

test_case_info_t  *waipio_testcases[] = {
	test_case_1,
	test_case_2,
	test_case_3,
	test_case_4,
	test_case_5,
	test_case_6,
	test_case_7,
	test_case_8,
	test_case_9,
	test_case_10,
	test_case_11,
	test_case_12,
	test_case_13,
	test_case_14,
	test_case_15,
	test_case_16,
	test_case_17,
	test_case_18,
	test_case_19,
	test_case_20,
	test_case_21,
	test_case_22,
};

int waipio_testcases_count = sizeof(waipio_testcases)/sizeof(waipio_testcases[0]);

// Canoe test cases following waipio_testcases pattern

// Basic camera pipeline test: Validates nominal operation of camera noc and csid clocks
// This tests the fundamental camera data path for image capture
static test_case_info_t test_case_canoe_1[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed camera/video workload: Tests concurrent operation of camera ife_lite, video mvs0, and tfe_0
// Validates resource sharing between camera and video subsystems at nominal voltage
static test_case_info_t test_case_canoe_2[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Multi-CCI client contention: Tests simultaneous operation of all CCI interfaces and CRE
// Validates resource arbitration when multiple camera sensors are active concurrently
static test_case_info_t test_case_canoe_3[] = {
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// High-frequency CPHY and MVS client combination: Tests maximum bandwidth scenario
// Validates system stability when CPHY and video subsystems operate at high frequencies
static test_case_info_t test_case_canoe_4[] = {
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Full camera pipeline test: Validates complete camera data path with all TFEs and AHB interfaces
// Tests nominal operation of entire camera subsystem including all processing elements
static test_case_info_t test_case_canoe_5[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Camera with multiple video streams: Tests camera pipeline with concurrent video streams
// Validates resource sharing when camera feeds multiple video processing paths
static test_case_info_t test_case_canoe_6[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0b_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0c_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Camera with video at SVS_L1: Tests camera pipeline with video subsystem at lower voltage
// Validates voltage corner transition scenarios between camera and video subsystems
static test_case_info_t test_case_canoe_7[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests camera subsystem with most components at LOW_SVS
// Validates stability when camera components operate at different voltage levels
static test_case_info_t test_case_canoe_8[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// CCI clients at LOW_SVS with CRE at SVS_L1: Tests voltage scaling across CCI interfaces
// Validates resource arbitration when CCI clients operate at different voltage corners
static test_case_info_t test_case_canoe_9[] = {
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// CPHY and CSI timers at SVS_L1: Tests high-speed camera interface at lower voltage
// Validates stability of camera physical layer when operating at reduced voltage
static test_case_info_t test_case_canoe_10[] = {
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// High-voltage stress test: Validates system stability under maximum performance conditions
// Tests critical camera components at TURBO voltage level to simulate peak workload stress
static test_case_info_t test_case_canoe_11[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Extreme concurrency stress test: Validates resource arbitration under maximum client contention
// Tests all camera/video clocks simultaneously at TURBO level with maximum client count
static test_case_info_t test_case_canoe_12[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"video_cc_mvs0b_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"video_cc_mvs0c_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Display at SVS_L1 with video at nominal: Tests voltage corner transition for display subsystem
// Validates stability when display operates at lower voltage while video subsystem runs at nominal
static test_case_info_t test_case_canoe_13[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFEs at LOW_SVS with IPE at SVS and BPS at NOM
// Validates stability during complex voltage transitions across camera processing elements
static test_case_info_t test_case_canoe_14[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates resource arbitration when camera components operate at different voltage levels
static test_case_info_t test_case_canoe_15[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates stability when video subsystem operates at SVS while display is at SVS_L1
static test_case_info_t test_case_canoe_16[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates stability when video subsystem operates at NOM while display is at SVS_L1
static test_case_info_t test_case_canoe_17[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when multiple IFE Lite operate at SVS with camera noc at SVS_L1
static test_case_info_t test_case_canoe_18[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IFE Lite CSID at LOW_SVS and OFE at SVS
// Validates stability when camera front-end operates at different voltage levels
static test_case_info_t test_case_canoe_19[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when video subsystem operates at SVS with camera noc at SVS_L1
static test_case_info_t test_case_canoe_20[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when video subsystem operates at LOW_SVS with camera noc at SVS_L1
static test_case_info_t test_case_canoe_21[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Throttle display: Tests system behavior when display is throttled
// Validates resource reallocation when display subsystem requests reduced performance
static test_case_info_t test_case_canoe_22[] = {
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

test_case_info_t *canoe_testcases[] = {
	test_case_canoe_1,
	test_case_canoe_2,
	test_case_canoe_3,
	test_case_canoe_4,
	test_case_canoe_5,
	test_case_canoe_6,
	test_case_canoe_7,
	test_case_canoe_8,
	test_case_canoe_9,
	test_case_canoe_10,
	test_case_canoe_11,
	test_case_canoe_12,
	test_case_canoe_13,
	test_case_canoe_14,
	test_case_canoe_15,
	test_case_canoe_16,
	test_case_canoe_17,
	test_case_canoe_18,
	test_case_canoe_19,
	test_case_canoe_20,
	test_case_canoe_21,
	test_case_canoe_22,
};

int canoe_testcases_count = ARRAY_SIZE(canoe_testcases);

// ART test cases following waipio_testcases pattern

// Basic camera pipeline test: Validates nominal operation of camera noc and csid clocks
// This tests the fundamental camera data path for image capture
static test_case_info_t test_case_art_1[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed camera/video workload: Tests concurrent operation of camera ife_lite, video mvs0, and tfe_0
// Validates resource sharing between camera and video subsystems at nominal voltage
static test_case_info_t test_case_art_2[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Multi-CCI client contention: Tests simultaneous operation of all CCI interfaces and CRE
// Validates resource arbitration when multiple camera sensors are active concurrently
static test_case_info_t test_case_art_3[] = {
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// High-frequency CPHY and MVS client combination: Tests maximum bandwidth scenario
// Validates system stability when CPHY and video subsystems operate at high frequencies
static test_case_info_t test_case_art_4[] = {
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Full camera pipeline test: Validates complete camera data path with all TFEs and AHB interfaces
// Tests nominal operation of entire camera subsystem including all processing elements
static test_case_info_t test_case_art_5[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Camera with multiple video streams: Tests camera pipeline with concurrent video streams
// Validates resource sharing when camera feeds multiple video processing paths
static test_case_info_t test_case_art_6[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0b_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0c_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Camera with video at SVS_L1: Tests camera pipeline with video subsystem at lower voltage
// Validates voltage corner transition scenarios between camera and video subsystems
static test_case_info_t test_case_art_7[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests camera subsystem with most components at LOW_SVS
// Validates stability when camera components operate at different voltage levels
static test_case_info_t test_case_art_8[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// CCI clients at LOW_SVS with CRE at SVS_L1: Tests voltage scaling across CCI interfaces
// Validates resource arbitration when CCI clients operate at different voltage corners
static test_case_info_t test_case_art_9[] = {
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// CPHY and CSI timers at SVS_L1: Tests high-speed camera interface at lower voltage
// Validates stability of camera physical layer when operating at reduced voltage
static test_case_info_t test_case_art_10[] = {
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// High-voltage stress test: Validates system stability under maximum performance conditions
// Tests critical camera components at TURBO voltage level to simulate peak workload stress
static test_case_info_t test_case_art_11[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Extreme concurrency stress test: Validates resource arbitration under maximum client contention
// Tests all camera/video clocks simultaneously at TURBO level with maximum client count
static test_case_info_t test_case_art_12[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi5phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0b_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0c_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Display at SVS_L1 with video at nominal: Tests voltage corner transition for display subsystem
// Validates stability when display operates at lower voltage while video subsystem runs at nominal
static test_case_info_t test_case_art_13[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at SVS and BPS at NOM
// Validates stability during complex voltage transitions across camera processing elements
static test_case_info_t test_case_art_14[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates resource arbitration when camera components operate at different voltage levels
static test_case_info_t test_case_art_15[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates stability when video subsystem operates at SVS while display is at SVS_L1
static test_case_info_t test_case_art_16[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates stability when video subsystem operates at NOM while display is at SVS_L1
static test_case_info_t test_case_art_17[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when multiple IFE Lite operate at SVS with camera noc at SVS_L1
static test_case_info_t test_case_art_18[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IFE Lite CSID at LOW_SVS and OFE at SVS
// Validates stability when camera front-end operates at different voltage levels
static test_case_info_t test_case_art_19[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when video subsystem operates at SVS with camera noc at SVS_L1
static test_case_info_t test_case_art_20[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when video subsystem operates at LOW_SVS with camera noc at SVS_L1
static test_case_info_t test_case_art_21[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Throttle display: Tests system behavior when display is throttled
// Validates resource reallocation when display subsystem requests reduced performance
static test_case_info_t test_case_art_22[] = {
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0a_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

test_case_info_t *art_testcases[] = {
	test_case_art_1,
	test_case_art_2,
	test_case_art_3,
	test_case_art_4,
	test_case_art_5,
	test_case_art_6,
	test_case_art_7,
	test_case_art_8,
	test_case_art_9,
	test_case_art_10,
	test_case_art_11,
	test_case_art_12,
	test_case_art_13,
	test_case_art_14,
	test_case_art_15,
	test_case_art_16,
	test_case_art_17,
	test_case_art_18,
	test_case_art_19,
	test_case_art_20,
	test_case_art_21,
	test_case_art_22,
};

int art_testcases_count = ARRAY_SIZE(art_testcases);

// Pebble test cases following art_testcases pattern
// Note: cam_cc_cci_2_clk_src, cam_cc_csi5phytimer_clk_src, and video_cc_mvs0a_clk_src
// are not supported on pebble and are excluded from these test cases.

// Basic camera pipeline test: Validates nominal operation of camera noc and csid clocks
// This tests the fundamental camera data path for image capture
static test_case_info_t test_case_pebble_1[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed camera/video workload: Tests concurrent operation of camera ife_lite, video mvs0, and tfe_0
// Validates resource sharing between camera and video subsystems at nominal voltage
static test_case_info_t test_case_pebble_2[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Multi-CCI client contention: Tests simultaneous operation of CCI interfaces and CRE
// Validates resource arbitration when multiple camera sensors are active concurrently
// Note: cam_cc_cci_2_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_3[] = {
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// High-frequency CPHY and MVS client combination: Tests maximum bandwidth scenario
// Validates system stability when CPHY and video subsystems operate at high frequencies
static test_case_info_t test_case_pebble_4[] = {
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Full camera pipeline test: Validates complete camera data path with all TFEs and AHB interfaces
// Tests nominal operation of entire camera subsystem including all processing elements
static test_case_info_t test_case_pebble_5[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Camera with multiple video streams: Tests camera pipeline with concurrent video streams
// Validates resource sharing when camera feeds multiple video processing paths
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_6[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0b_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0c_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Camera with video at SVS_L1: Tests camera pipeline with video subsystem at lower voltage
// Validates voltage corner transition scenarios between camera and video subsystems
static test_case_info_t test_case_pebble_7[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests camera subsystem with most components at LOW_SVS
// Validates stability when camera components operate at different voltage levels
static test_case_info_t test_case_pebble_8[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// CCI clients at LOW_SVS with CRE at SVS_L1: Tests voltage scaling across CCI interfaces
// Validates resource arbitration when CCI clients operate at different voltage corners
// Note: cam_cc_cci_2_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_9[] = {
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// CPHY and CSI timers at SVS_L1: Tests high-speed camera interface at lower voltage
// Validates stability of camera physical layer when operating at reduced voltage
static test_case_info_t test_case_pebble_10[] = {
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// High-voltage stress test: Validates system stability under maximum performance conditions
// Tests critical camera components at TURBO voltage level to simulate peak workload stress
// Note: cam_cc_cci_2_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_11[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Extreme concurrency stress test: Validates resource arbitration under maximum client contention
// Tests all camera/video clocks simultaneously at TURBO level with maximum client count
// Note: cam_cc_cci_2_clk_src, cam_cc_csi5phytimer_clk_src, and video_cc_mvs0a_clk_src
// are not supported on pebble
static test_case_info_t test_case_pebble_12[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_tfe_2_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_fast_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cci_1_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cre_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_cphy_rx_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi2phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi3phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_csi4phytimer_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0b_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"video_cc_mvs0c_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"eva_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Display at SVS_L1 with video at nominal: Tests voltage corner transition for display subsystem
// Validates stability when display operates at lower voltage while video subsystem runs at nominal
static test_case_info_t test_case_pebble_13[] = {
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at SVS and BPS at NOM
// Validates stability during complex voltage transitions across camera processing elements
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_14[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates resource arbitration when camera components operate at different voltage levels
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_15[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates stability when video subsystem operates at SVS while display is at SVS_L1
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_16[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and BPS at NOM
// Validates stability when video subsystem operates at NOM while display is at SVS_L1
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_17[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when multiple IFE Lite operate at SVS with camera noc at SVS_L1
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_18[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IFE Lite CSID at LOW_SVS and OFE at SVS
// Validates stability when camera front-end operates at different voltage levels
static test_case_info_t test_case_pebble_19[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when video subsystem operates at SVS with camera noc at SVS_L1
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_20[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Mixed voltage camera pipeline: Tests IFE Lite at LOW_SVS with IPE at NOM and Slow AHB at NOM
// Validates stability when video subsystem operates at LOW_SVS with camera noc at SVS_L1
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_21[] = {
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ife_lite_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1},
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

// Throttle display: Tests system behavior when display is throttled
// Validates resource reallocation when display subsystem requests reduced performance
// Note: video_cc_mvs0a_clk_src is not supported on pebble
static test_case_info_t test_case_pebble_22[] = {
	{"video_cc_mvs0_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_slow_ahb_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ipe_nps_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ofe_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_camnoc_rt_axi_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi0phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_csi1phytimer_clk_src", MMRM_TEST_VDD_LEVEL_NOM},
	{"cam_cc_ife_lite_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

test_case_info_t *pebble_testcases[] = {
	test_case_pebble_1,
	test_case_pebble_2,
	test_case_pebble_3,
	test_case_pebble_4,
	test_case_pebble_5,
	test_case_pebble_6,
	test_case_pebble_7,
	test_case_pebble_8,
	test_case_pebble_9,
	test_case_pebble_10,
	test_case_pebble_11,
	test_case_pebble_12,
	test_case_pebble_13,
	test_case_pebble_14,
	test_case_pebble_15,
	test_case_pebble_16,
	test_case_pebble_17,
	test_case_pebble_18,
	test_case_pebble_19,
	test_case_pebble_20,
	test_case_pebble_21,
	test_case_pebble_22,
};

int pebble_testcases_count = ARRAY_SIZE(pebble_testcases);

static test_case_info_t cornercases_1 [] = {
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 3},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 2},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 2},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 3},

	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

static test_case_info_t cornercases_2 [] = {
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS, 1, 3},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS, 1, 2},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 2},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 3},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1, 1, 1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

test_case_info_t *waipio_cornercase_testcases [] = {
	cornercases_1,
	cornercases_2,
};

int waipio_cornercase_testcases_count = sizeof(waipio_cornercase_testcases)/sizeof(waipio_cornercase_testcases[0]);

static test_case_info_t pebble_cornercases_1[] = {
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS_D1, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM_L1, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L1, 1, 1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

static test_case_info_t pebble_cornercases_2[] = {
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS_D2, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_LOW_SVS_D1, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_SVS_L1, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_NOM, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO, 1, 1},
	{"cam_cc_csid_clk_src", MMRM_TEST_VDD_LEVEL_TURBO_L3, 1, 1},
	{"", MMRM_TEST_VDD_LEVEL_MAX}
};

test_case_info_t *pebble_cornercase_testcases[] = {
	pebble_cornercases_1,
	pebble_cornercases_2,
};

int pebble_cornercase_testcases_count = ARRAY_SIZE(pebble_cornercase_testcases);

static int test_mmrm_testcase_client_register(struct platform_device *pdev,
	test_case_info_t *pcase)
{
	struct clk *clk;
	int rc = TEST_MMRM_SUCCESS;
	// Create client descriptor
	struct mmrm_client_desc desc = {
		MMRM_CLIENT_CLOCK,          // client type
		{},                         // clock client descriptor
		MMRM_CLIENT_PRIOR_HIGH,     // client priority
		NULL,                       // pvt_data
		test_mmrm_client_callback   // callback fn
	};

	desc.client_info.desc.client_domain = pcase->client_domain;
	desc.client_info.desc.client_id = pcase->client_id;
	strscpy((char *)(desc.client_info.desc.name), pcase->name,
		MMRM_CLK_CLIENT_NAME_SIZE);

	// Get clk
	clk = clk_get(&pdev->dev, (const char *)&desc.client_info.desc.name);
	if (IS_ERR_OR_NULL(clk)) {
		pr_info("%s: domain(%d) client_id(%d) name(%s) Failed clk_get\n",
				__func__, desc.client_info.desc.client_domain,
		desc.client_info.desc.client_id, desc.client_info.desc.name);
		rc = -TEST_MMRM_FAIL_CLKGET;
		goto err_clk;
	}
	desc.client_info.desc.clk = clk;

	// Register client
	pcase->client = test_mmrm_client_register(&desc);

err_clk:
	return rc;
}

static int test_mmrm_run_one_case(struct platform_device *pdev,
	test_case_info_t *pcase)
{
	struct mmrm_client_data    client_data;
	unsigned long val;
	test_case_info_t *p = pcase;
	int rc = TEST_MMRM_SUCCESS;

	client_data = (struct mmrm_client_data){0, MMRM_CLIENT_DATA_FLAG_RESERVE_ONLY};

	while (p->vdd_level != MMRM_TEST_VDD_LEVEL_MAX) {
		val = p->clk_rate[p->vdd_level];
		rc = test_mmrm_testcase_client_register(pdev, p);
		if ((rc != TEST_MMRM_SUCCESS) || (IS_ERR_OR_NULL(p->client))) {
			pr_info("%s: client(%s) fail register\n", __func__,
						p->name);
			rc = -TEST_MMRM_FAIL_REGISTER;
			break;
		}

		if (p->num_hw_blocks == 0) {
			client_data.num_hw_blocks = 1;
		} else {
			client_data.num_hw_blocks = p->num_hw_blocks;
		}

		pr_info("%s: domain:%d  csid:%d num_hw_block:%d\n",
					__func__,
					p->client_domain,
					p->client_id,
					client_data.num_hw_blocks);

		if (test_mmrm_client_set_value(p->client, &client_data, val) != 0) {
			rc = -TEST_MMRM_FAIL_SETVALUE;
			break;
		}

		p++;
	}

	p = pcase;
	while (p->vdd_level != MMRM_TEST_VDD_LEVEL_MAX) {
		if (!IS_ERR_OR_NULL(p->client)) {
			test_mmrm_client_set_value(p->client, &client_data, 0);
			test_mmrm_client_deregister(p->client);
		}
		p++;
	}

	return rc;
}

static int test_mmrm_populate_testcase(struct platform_device *pdev,
	test_case_info_t **pcase, int count)
{
	int i;
	test_case_info_t **p = pcase, *ptr;
	struct clock_rate *p_clk_rate;

	if (pcase[0]->client_id != 0)
		return 0;

	for (i=0; i < count; i++, p++) 	{
		ptr = *p;
		while (ptr->vdd_level != MMRM_TEST_VDD_LEVEL_MAX) {
			p_clk_rate = find_clk_by_name(ptr->name);
			if (p_clk_rate != NULL) {
				ptr->client_domain = p_clk_rate->domain;
				ptr->client_id = p_clk_rate->id;
				memcpy(ptr->clk_rate, p_clk_rate->clk_rates, sizeof(ptr->clk_rate));

				if (ptr->num_hw_blocks == 0)
					ptr->num_hw_blocks = 1;
			}
			ptr++;
		}
	}
	return i;
}

void test_mmrm_concurrent_client_cases(struct platform_device *pdev,
	test_case_info_t **testcases, int count)
{
	test_case_info_t **p = testcases;
	int i;
	int size, rc, pass = 0;
	int *result_ptr;

	pr_info("%s: Started\n", __func__);

	size = sizeof(int) * count;

	test_mmrm_populate_testcase(pdev, testcases, count);

	result_ptr = kzalloc(size, GFP_KERNEL);
	if (IS_ERR_OR_NULL(result_ptr)) {
		pr_info("%s: failed to allocate memory for concurrent client test\n",
			__func__);
		goto err_fail_alloc_result_ptr;
	}

	p = testcases;
	for (i = 0; i < count; i++, p++) {
		pr_info("%s: testcase: %d -----\n", __func__, i);
		rc = test_mmrm_run_one_case(pdev, *p);
		result_ptr[i] = rc;
		if (rc == TEST_MMRM_SUCCESS)
			pass++;
	}

	pr_info("%s: Finish concurrent client tests (pass / total): (%d / %d)\n",
			__func__, pass, count);

	for (i = 0; i < count; i++) {
		if (result_ptr[i] != TEST_MMRM_SUCCESS)
			pr_info("%s: Failed client test# %d reason %d\n",
				__func__, i, result_ptr[i]);
	}
	kfree(result_ptr);

err_fail_alloc_result_ptr:
	;

}

void test_mmrm_switch_volt_corner_client_testcases(struct platform_device *pdev,
	test_case_info_t **testcases, int count)
{
	test_case_info_t **p = testcases;
	int i;
	int size, rc, pass = 0;
	int *result_ptr;

	pr_info("%s: Started\n", __func__);

	size = sizeof(int) * count;

	test_mmrm_populate_testcase(pdev, testcases, count);

	result_ptr = kzalloc(size, GFP_KERNEL);
	if (IS_ERR_OR_NULL(result_ptr)) {
		pr_info("%s: failed to allocate memory for concurrent client test\n",
			__func__);
		goto err_fail_alloc_result_ptr;
	}

	p = testcases;
	for (i = 0; i < count; i++, p++) {
		pr_info("%s: switch volt corner testcase: %d -----\n", __func__, i);
		rc = test_mmrm_run_one_case(pdev, *p);
		result_ptr[i] = rc;
		if (rc == TEST_MMRM_SUCCESS)
			pass++;
	}

	pr_info("%s: Finish switch volt corner client tests (pass / total): (%d / %d)\n",
			__func__, pass, count);

	for (i = 0; i < count; i++) {
		if (result_ptr[i] != TEST_MMRM_SUCCESS)
			pr_info("%s: Failed client test# %d reason %d\n",
				__func__, i, result_ptr[i]);
	}
	kfree(result_ptr);

err_fail_alloc_result_ptr:
	;

}

// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <net/genetlink.h>
#include <net/ipv6.h>
#include "rmnet_module.h"
#include "rmnet_shs_ngenl.h"
#include "rmnet_shs_modules.h"
#include "rmnet_shs_common.h"
#include "rmnet_shs_ll.h"

/* Update corresponding value in userspace */
#define RMNET_SHS_NGENL_CMD_MAX RMNET_SHS_NGENL_CMD_PAUSE_IND
#define RMNET_SHS_NGENL_ATTR_MAX RMNET_SHS_NGENL_ATTR_WORKQUEUE_EXECUTION_TICK

static const struct nla_policy
rmnet_shs_ngenl_cmd_flow_move_req_policy[RMNET_SHS_NGENL_ATTR_MAX + 1] = {
	[RMNET_SHS_NGENL_ATTR_FLOW_COUNT]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_LIST]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_ENTRY]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_HASH]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_MOVE_SUGG_TYPE]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_MOVE_CURR_CPU]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_MOVE_DEST_CPU]		= { .type = NLA_U16 },
};

static const struct nla_policy
rmnet_shs_ngenl_cmd_flow_segmentation_req_policy[RMNET_SHS_NGENL_ATTR_MAX + 1] = {
	[RMNET_SHS_NGENL_ATTR_FLOW_COUNT]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_LIST]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_ENTRY]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_HASH]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_SEGS_PER_SKB]		= { .type = NLA_U32 },
};

static const struct nla_policy
rmnet_shs_ngenl_cmd_quick_ack_req_policy[RMNET_SHS_NGENL_ATTR_MAX + 1] = {
	[RMNET_SHS_NGENL_ATTR_FLOW_COUNT]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_LIST]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_ENTRY]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_HASH]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_FLOW_QUICK_ACK_THRESH]	= { .type = NLA_U32 },
};

static const struct nla_policy rmnet_shs_ngenl_cmd_boot_req_policy[RMNET_SHS_NGENL_ATTR_MAX + 1] = {
	[RMNET_SHS_NGENL_ATTR_BOOT_FEATURE_MASK]	= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_BOOT_NON_PERF_MASK]	= { .type = NLA_U8 },
	[RMNET_SHS_NGENL_ATTR_BOOT_USR_VERSION]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_BOOT_CPU_FREQ_BOOST_VAL]	= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_BOOT_CPU_COUNT]		= { .type = NLA_U8 },
	[RMNET_SHS_NGENL_ATTR_BOOT_CPU_FEATURE_LIST]	= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_BOOT_CPU_FEATURE_ENTRY]	= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_BOOT_RX_MIN_PPS_THRESH]	= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_BOOT_RX_MAX_PPS_THRESH]	= { .type = NLA_U32 },
};

static const struct nla_policy rmnet_shs_ngenl_phy_change_policy[RMNET_SHS_NGENL_ATTR_MAX + 1] = {
	[RMNET_SHS_NGENL_ATTR_PHY_OLD_CPU]	= { .type = NLA_U8 },
	[RMNET_SHS_NGENL_ATTR_PHY_NEW_CPU]	= { .type = NLA_U8 },
};

static const struct nla_policy
rmnet_shs_ngenl_cmd_flow_cleanup_req_policy[RMNET_SHS_NGENL_ATTR_MAX + 1] = {
	[RMNET_SHS_NGENL_ATTR_FLOW_COUNT]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_LIST]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_ENTRY]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_HASH]		= { .type = NLA_U32 },
};

static const struct nla_policy
rmnet_shs_ngenl_cmd_flow_ll_req_policy[RMNET_SHS_NGENL_ATTR_MAX + 1] = {
	[RMNET_SHS_NGENL_ATTR_FLOW_COUNT]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_LIST]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_ENTRY]		= { .type = NLA_NESTED },
	[RMNET_SHS_NGENL_ATTR_FLOW_LL]			= { .type = NLA_U8 },
	[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]		= { .type = NLA_U8 },
	[RMNET_SHS_NGENL_ATTR_FLOW_TRANS_PROTO]		= { .type = NLA_U8 },
	[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6]		= { .type = NLA_BINARY,
							    .len = sizeof(struct in6_addr) },
	[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6]		= { .type = NLA_BINARY,
							    .len = sizeof(struct in6_addr) },
	[RMNET_SHS_NGENL_ATTR_FLOW_SPORT]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_DPORT]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4_MASK]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6_MASK]		= { .type = NLA_BINARY,
							    .len = sizeof(struct in6_addr) },
	[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4_MASK]		= { .type = NLA_U32 },
	[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6_MASK]		= { .type = NLA_BINARY,
							    .len = sizeof(struct in6_addr) },
	[RMNET_SHS_NGENL_ATTR_FLOW_SPORT_MAX]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_DPORT_MAX]		= { .type = NLA_U16 },
	[RMNET_SHS_NGENL_ATTR_FLOW_TIMEOUT]		= { .type = NLA_U8 },
};

static const struct genl_multicast_group rmnet_shs_ngenl_mcgrps[] = {
	[RMNET_SHS_NGENL_MULTICAST_GROUP_0] = { .name = RMNET_SHS_NGENL_MULTICAST_NAME_0, },
};

static struct page *rmnet_shs_ngenl_cmd_flow_list_ind_page = NULL;

int rmnet_shs_ngenl_cmd_flow_move_req_doit(struct sk_buff *skb, struct genl_info *info);
int rmnet_shs_ngenl_cmd_flow_segmentation_req_doit(struct sk_buff *skb, struct genl_info *info);
int rmnet_shs_ngenl_cmd_quick_ack_req_doit(struct sk_buff *skb, struct genl_info *info);
int rmnet_shs_ngenl_cmd_boot_req_doit(struct sk_buff *skb, struct genl_info *info);
int rmnet_shs_ngenl_cmd_phy_change(struct sk_buff *skb, struct genl_info *info);
int rmnet_shs_ngenl_cmd_flow_cleanup_req_doit(struct sk_buff *skb, struct genl_info *info);
int rmnet_shs_ngenl_cmd_flow_ll_req_doit(struct sk_buff *skb, struct genl_info *info);

static const struct genl_ops rmnet_shs_ngenl_ops[] = {
	{
		.cmd = RMNET_SHS_NGENL_CMD_FLOW_MOVE_REQ,
		.flags = 0,
		.policy = rmnet_shs_ngenl_cmd_flow_move_req_policy,
		.doit = rmnet_shs_ngenl_cmd_flow_move_req_doit,
		.dumpit = NULL,
	},
	{
		.cmd = RMNET_SHS_NGENL_CMD_FLOW_SEGMENTATION_REQ,
		.flags = 0,
		.policy = rmnet_shs_ngenl_cmd_flow_segmentation_req_policy,
		.doit = rmnet_shs_ngenl_cmd_flow_segmentation_req_doit,
		.dumpit = NULL,
	},
	{
		.cmd = RMNET_SHS_NGENL_CMD_QUICK_ACK_REQ,
		.flags = 0,
		.policy = rmnet_shs_ngenl_cmd_quick_ack_req_policy,
		.doit = rmnet_shs_ngenl_cmd_quick_ack_req_doit,
		.dumpit = NULL,
	},
	{
		.cmd = RMNET_SHS_NGENL_CMD_BOOT_REQ,
		.flags = 0,
		.policy = rmnet_shs_ngenl_cmd_boot_req_policy,
		.doit = rmnet_shs_ngenl_cmd_boot_req_doit,
		.dumpit = NULL,
	},
	{
		.cmd = RMNET_SHS_NGENL_CMD_PHY_CHANGE_REQ,
		.flags = 0,
		.policy = rmnet_shs_ngenl_phy_change_policy,
		.doit = rmnet_shs_ngenl_cmd_phy_change,
		.dumpit = NULL,
	},
	{
		.cmd = RMNET_SHS_NGENL_CMD_FLOW_CLEANUP_REQ,
		.flags = 0,
		.policy = rmnet_shs_ngenl_cmd_flow_cleanup_req_policy,
		.doit = rmnet_shs_ngenl_cmd_flow_cleanup_req_doit,
		.dumpit = NULL,
	},
	{
		.cmd = RMNET_SHS_NGENL_CMD_FLOW_LL_REQ,
		.flags = 0,
		.policy = rmnet_shs_ngenl_cmd_flow_ll_req_policy,
		.doit = rmnet_shs_ngenl_cmd_flow_ll_req_doit,
		.dumpit = NULL,
	},
};

struct genl_family rmnet_shs_ngenl_family __ro_after_init = {
	.hdrsize = 0,
	.name = RMNET_SHS_NGENL_FAMILY_NAME,
	.version = RMNET_SHS_NGENL_VERSION,
	.maxattr = RMNET_SHS_NGENL_ATTR_MAX,
	.policy = NULL,
	.ops = rmnet_shs_ngenl_ops,
	.n_ops = ARRAY_SIZE(rmnet_shs_ngenl_ops),
	.mcgrps = rmnet_shs_ngenl_mcgrps,
	.n_mcgrps = ARRAY_SIZE(rmnet_shs_ngenl_mcgrps),
};

uint32_t rmnet_shs_genl_rx_pkt_size[RMNET_SHS_NGENL_RX_PKT_SIZE_1500_1599 + 1];

static void rmnet_shs_genl_rx_pkt_parse(u16 len, u8 count)
{
	u32 index;

	/* Clamp length to maximum supported size of 1500 bytes */
	if (len > 1500)
		len = 1500;

	/* Calculate bucket index (0-15)
	 * Packets 0-99 -> 0, 100-199 -> 1, ..., 1400-1499 -> 14, 1500 -> 15
	 */
	index = len / 100;

	rmnet_shs_genl_rx_pkt_size[index] += count;
}

static void rmnet_shs_genl_reset_rx_pkt_size(void)
{
	memset(rmnet_shs_genl_rx_pkt_size, 0,
	       (RMNET_SHS_NGENL_RX_PKT_SIZE_1500_1599 + 1) * sizeof(uint32_t));
}

static const struct rmnet_module_hook_register_info
rmnet_shs_ngenl_module_hooks[] = {
	{
		.hooknum = RMNET_MODULE_HOOK_SHS_NGENL_RX_PKT_PARSE,
		.func = rmnet_shs_genl_rx_pkt_parse,
	},
};

static bool rmnet_shs_ngenl_has_nonzero_pkt_sizes(void)
{
	int i = 0;

	for (i = 0; i <= RMNET_SHS_NGENL_RX_PKT_SIZE_1500_1599; i++) {
		if (rmnet_shs_genl_rx_pkt_size[i] != 0)
			return true;
	}
	return false;
}

static int rmnet_shs_ngenl_add_pkt_sizes(struct sk_buff *skb)
{
	struct nlattr *size_list_attr, *size_entry_attr;
	int i;

	/* Check if there are any non-zero packet sizes */
	if (!rmnet_shs_ngenl_has_nonzero_pkt_sizes())
		return 0;

	size_list_attr = nla_nest_start(skb, RMNET_SHS_NGENL_ATTR_RX_SIZE_LIST);
	if (!size_list_attr) {
		pr_err("%s(): Failed to start packet size list nesting\n", __func__);
		return -EMSGSIZE;
	}

	for (i = 0; i <= RMNET_SHS_NGENL_RX_PKT_SIZE_1500_1599; i++) {
		/* Skip zero entries */
		if (rmnet_shs_genl_rx_pkt_size[i] == 0)
			continue;

		size_entry_attr = nla_nest_start(skb, RMNET_SHS_NGENL_ATTR_RX_SIZE_ENTRY);
		if (!size_entry_attr) {
			pr_err("%s(): Failed to start packet size entry nesting\n", __func__);
			return -EMSGSIZE;
		}

		if (nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_RX_PKT_SIZE_RANGE, i) ||
		    nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_RX_PKT_SIZE_COUNT,
				rmnet_shs_genl_rx_pkt_size[i])) {
			pr_err("%s(): Failed to add packet size attributes\n", __func__);
			return -EMSGSIZE;
		}

		nla_nest_end(skb, size_entry_attr);
	}

	nla_nest_end(skb, size_list_attr);
	return 0;
}

void rmnet_shs_ngenl_send_flows(void)
{
	void *msg_head = NULL, *flows_attr = NULL, *vaddr = NULL;
	struct rmnet_shs_wq_hstat_s *hnode = NULL;
	struct rmnet_shs_skbn_s *node_p = NULL;
	u16 sport = 0, dport = 0, idx = 0;
	struct sk_buff *skb = NULL;
	u64 pb_marker_seq = 0;
	int refcnt = 0;
	int rc = 0;

	refcnt = page_ref_count(rmnet_shs_ngenl_cmd_flow_list_ind_page);
	if (refcnt != 1) {
		pr_err("%s(): Page has invalid refcount %d\n", __func__, refcnt);
		goto err0;
	}

	page_ref_inc(rmnet_shs_ngenl_cmd_flow_list_ind_page);
	vaddr = page_address(rmnet_shs_ngenl_cmd_flow_list_ind_page);
	memset(vaddr, 0, RMNET_SHS_NGENL_CMD_FLOW_LIST_IND_SIZE);

	skb = build_skb(vaddr, RMNET_SHS_NGENL_CMD_FLOW_LIST_IND_SIZE);
	if (!skb) {
		/* The reference to the page needs to be explicitly decremented in this case
		 * only. In all other cases, the reference will automatically be decremented
		 * when the skb is freed.
		 */
		put_page(rmnet_shs_ngenl_cmd_flow_list_ind_page);
		pr_err("%s(): Failed to allocate skb for multicast\n", __func__);
		goto err0;
	}

	msg_head = genlmsg_put(skb, 0, 0, &rmnet_shs_ngenl_family, 0,
			       RMNET_SHS_NGENL_CMD_FLOW_LIST_IND);
	if (!msg_head) {
		pr_err("%s(): Failed to assign message header\n", __func__);
		goto err1;
	}

	if (rmnet_shs_cfg.port)
		pb_marker_seq = rmnet_shs_cfg.port->stats.pb_marker_seq;

	if (nla_put_u64_64bit(skb, RMNET_SHS_NGENL_ATTR_CURR_TIME, ktime_get_boottime_ns(),
			      RMNET_SHS_NGENL_ATTR_PAD) ||
	    nla_put_u64_64bit(skb, RMNET_SHS_NGENL_ATTR_PB_MARKER_SEQ, pb_marker_seq,
			      RMNET_SHS_NGENL_ATTR_PAD) ||
	    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_ISOLATION_MASK, rmnet_shs_halt_mask) ||
	    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_RESERVE_MASK, rmnet_shs_reserve_mask) ||
	    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_TITANIUM_MASK, 0x0) ||
	    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_ONLINE_MASK, rmnet_shs_get_online_mask())) {
		pr_err("%s(): Failed to assign common attributes\n", __func__);
		goto err1;
	}

	/* Add packet size statistics if available */
	rc = rmnet_shs_ngenl_add_pkt_sizes(skb);
	if (rc < 0) {
		pr_err("%s(): Failed to add packet sizes\n", __func__);
		goto err1;
	}

	flows_attr = nla_nest_start(skb, RMNET_SHS_NGENL_ATTR_FLOW_LIST);
	if (!flows_attr) {
		pr_err("%s(): Failed to start first level nesting\n", __func__);
		goto err1;
	}

	rcu_read_lock();
	list_for_each_entry_rcu(hnode, &rmnet_shs_wq_hstat_tbl, hstat_node_id) {
		void *flow_attr;

		flow_attr = nla_nest_start(skb, RMNET_SHS_NGENL_ATTR_FLOW_ENTRY);
		if (!flow_attr) {
			pr_err("%s(): Failed to start second level nesting\n", __func__);
			goto err2;
		}

		node_p = rcu_dereference(hnode->node);
		if (!node_p) {
			/* This is the only case where it is acceptable to continue with the
			 * processing as there is no error due to lack of memory while copying.
			 */
			pr_err("%s(): Failed to dereference node\n", __func__);
			nla_nest_cancel(skb, flow_attr);
			continue;
		}

		if (hnode->skb_tport_proto == IPPROTO_TCP) {
			sport = node_p->trans_hdr.tp.source;
			dport = node_p->trans_hdr.tp.dest;
		} else if (hnode->skb_tport_proto == IPPROTO_UDP) {
			sport = node_p->trans_hdr.up.source;
			dport = node_p->trans_hdr.up.dest;
		}

		if (nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_FLOW_HASH, hnode->hash) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_CPU_NUM, hnode->current_cpu) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_MUX_ID, hnode->mux_id) ||
		    nla_put_u16(skb, RMNET_SHS_NGENL_ATTR_FLOW_SPORT, sport) ||
		    nla_put_u16(skb, RMNET_SHS_NGENL_ATTR_FLOW_DPORT, dport) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_TRANS_PROTO,
			       hnode->skb_tport_proto) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY,
			       (node_p->ip_fam == SHSUSR_IPV4) ? AF_INET : AF_INET6) ||
		    nla_put_u64_64bit(skb, RMNET_SHS_NGENL_ATTR_FLOW_RX_SKBS, hnode->rx_skb,
				      RMNET_SHS_NGENL_ATTR_PAD) ||
		    nla_put_u64_64bit(skb, RMNET_SHS_NGENL_ATTR_FLOW_RX_BYTES, hnode->rx_bytes,
				      RMNET_SHS_NGENL_ATTR_PAD) ||
		    nla_put_u64_64bit(skb, RMNET_SHS_NGENL_ATTR_FLOW_HW_COAL_BYTES,
				      hnode->hw_coal_bytes, RMNET_SHS_NGENL_ATTR_PAD) ||
		    nla_put_u64_64bit(skb, RMNET_SHS_NGENL_ATTR_FLOW_HW_COAL_BUFSIZE,
				      hnode->hw_coal_bufsize, RMNET_SHS_NGENL_ATTR_PAD) ||
		    nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_FLOW_QUICK_ACK_THRESH,
				hnode->ack_thresh) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_LL,
			       hnode->low_latency == RMNET_SHS_LOW_LATENCY_MATCH) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_L4S, node_p->l4s) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_TRUE_LL,
			       hnode->low_latency == RMNET_SHS_TRUE_LOW_LATENCY) ||
		    nla_put_u8(skb, RMNET_SHS_NGENL_ATTR_FLOW_ECN_CAPABLE, node_p->ecn_capable) ||
		    nla_put_u64_64bit(skb, RMNET_SHS_NGENL_ATTR_RX_DSCP_PKTS,
				      node_p->rx_dscp_pkts, RMNET_SHS_NGENL_ATTR_PAD)) {
			pr_err("%s(): Failed to assign common flow attributes\n", __func__);
			goto err2;
		}

		if (node_p->ip_fam == SHSUSR_IPV4) {
			if (nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_FLOW_SADDR4,
					node_p->ip_hdr.v4hdr.saddr) ||
			    nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_FLOW_DADDR4,
					node_p->ip_hdr.v4hdr.daddr)) {
				pr_err("%s(): Failed to assign flow IPv4 address\n", __func__);
				goto err2;
			}
		} else if (node_p->ip_fam == SHSUSR_IPV6) {
			if (nla_put(skb, RMNET_SHS_NGENL_ATTR_FLOW_SADDR6,
				    16, &(node_p->ip_hdr.v6hdr.saddr)) ||
			    nla_put(skb, RMNET_SHS_NGENL_ATTR_FLOW_DADDR6,
				    16, &(node_p->ip_hdr.v6hdr.daddr))) {
				pr_err("%s(): Failed to assign flow IPv6 address\n", __func__);
				goto err2;
			}
		}

		nla_nest_end(skb, flow_attr);
		idx++;
	}
	rcu_read_unlock();

	nla_nest_end(skb, flows_attr);

	if (nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_FLOW_COUNT, idx)) {
		pr_err("%s(): Failed to assign flow count\n", __func__);
		goto err1;
	}

	genlmsg_end(skb, msg_head);

	genlmsg_multicast(&rmnet_shs_ngenl_family, skb, 0, RMNET_SHS_NGENL_MULTICAST_GROUP_0,
			  GFP_ATOMIC);
	goto err0;

err2:
	/* This label is only reached from inside the RCU-protected section */
	rcu_read_unlock();
err1:
	/* This label can be reached either after err2 (RCU already unlocked)
	 * or directly from outside the RCU-protected section.
	 */
	nlmsg_free(skb);
err0:
	rmnet_shs_genl_reset_rx_pkt_size();
	return;
}

void rmnet_shs_ngenl_cmd_ping_ind_multicast(u32 perf_duration)
{
	struct sk_buff *skb;
	void *msg_head;

	skb = genlmsg_new(NLMSG_GOODSIZE, GFP_ATOMIC);
	if (!skb) {
		pr_err("%s(): Unable to allocate genlmsg\n", __func__);
		goto err0;
	}

	msg_head = genlmsg_put(skb, 0, 0, &rmnet_shs_ngenl_family, 0,
			       RMNET_SHS_NGENL_CMD_PING_IND);
	if (!msg_head) {
		pr_err("%s(): Unable to put genlmsg\n", __func__);
		goto err1;
	}

	if (nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_PERF_LOCK_DURATION, perf_duration)) {
		pr_err("%s(): Unable to add attribute\n", __func__);
		goto err1;
	}

	genlmsg_end(skb, msg_head);

	genlmsg_multicast(&rmnet_shs_ngenl_family, skb, 0, RMNET_SHS_NGENL_MULTICAST_GROUP_0,
			  GFP_ATOMIC);
	goto err0;

err1:
	nlmsg_free(skb);
err0:
	return;
}

void rmnet_shs_ngenl_cmd_pause_ind_multicast(void)
{
	struct sk_buff *skb;
	void *msg_head;

	skb = genlmsg_new(NLMSG_GOODSIZE, GFP_ATOMIC);
	if (!skb) {
		pr_err("%s(): Unable to allocate genlmsg\n", __func__);
		goto err0;
	}

	msg_head = genlmsg_put(skb, 0, 0, &rmnet_shs_ngenl_family, 0,
			       RMNET_SHS_NGENL_CMD_PAUSE_IND);
	if (!msg_head) {
		pr_err("%s(): Unable to put genlmsg\n", __func__);
		goto err1;
	}

	if (nla_put_u32(skb, RMNET_SHS_NGENL_ATTR_WORKQUEUE_EXECUTION_TICK, rmnet_shs_wq_tick)) {
		pr_err("%s(): Unable to add attribute\n", __func__);
		goto err1;
	}

	genlmsg_end(skb, msg_head);

	genlmsg_multicast(&rmnet_shs_ngenl_family, skb, 0, RMNET_SHS_NGENL_MULTICAST_GROUP_0,
			  GFP_ATOMIC);
	goto err0;

err1:
	nlmsg_free(skb);
err0:
	return;
}

static int rmnet_shs_ngenl_validate_flow_request(struct genl_info *info, u16 *flow_count)
{
	if (!info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_COUNT]) {
		pr_err("%s(): Missing flow count attribute\n", __func__);
		return -EINVAL;
	}

	*flow_count = nla_get_u16(info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_COUNT]);
	if (*flow_count > RMNET_SHS_NGENL_MAX_FLOWS) {
		pr_err("%s(): Number of flows %u greater than supported max %u\n",
		       __func__, *flow_count, RMNET_SHS_NGENL_MAX_FLOWS);
		return -ERANGE;
	}

	if (!info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_LIST]) {
		pr_err("%s(): Missing flow list attribute\n", __func__);
		return -EINVAL;
	}

	return 0;
}

static int rmnet_shs_ngenl_prepare_response(struct genl_info *info, u16 op_status_count,
					   u8 cmd_type, const u8 *status_codes)
{
	int rc = 0, ret = -1, i = 0;
	struct sk_buff *resp_skb;
	void *msg_head;

	if (!status_codes) {
		pr_err("%s(): NULL status_codes array\n", __func__);
		return -EINVAL;
	}

	resp_skb = genlmsg_new(NLMSG_GOODSIZE, GFP_KERNEL);
	if (!resp_skb) {
		ret = -ENOMEM;
		goto err0;
	}

	msg_head = genlmsg_put(resp_skb, info->snd_portid, info->snd_seq,
			       &rmnet_shs_ngenl_family, 0, cmd_type);
	if (!msg_head) {
		ret = -EMSGSIZE;
		goto err1;
	}

	rc = nla_put_u16(resp_skb, RMNET_SHS_NGENL_ATTR_OP_STATUS_COUNT,
			 op_status_count);
	if (rc) {
		ret = -EMSGSIZE;
		goto err1;
	}

	struct nlattr *nested_list;
	nested_list = nla_nest_start(resp_skb, RMNET_SHS_NGENL_ATTR_OP_STATUS_LIST);
	if (!nested_list) {
		ret = -EMSGSIZE;
		goto err1;
	}

	for (i = 0; i < op_status_count; i++) {
		struct nlattr *nested_entry;

		nested_entry = nla_nest_start(resp_skb,
						RMNET_SHS_NGENL_ATTR_OP_STATUS_ENTRY);
		if (!nested_entry) {
			ret = -EMSGSIZE;
			goto err1;
		}

		rc = nla_put_u8(resp_skb, RMNET_SHS_NGENL_ATTR_OP_STATUS_CODE,
				status_codes[i]);
		if (rc) {
			ret = -EMSGSIZE;
			goto err1;
		}

		nla_nest_end(resp_skb, nested_entry);
	}

	nla_nest_end(resp_skb, nested_list);

	genlmsg_end(resp_skb, msg_head);
	return genlmsg_reply(resp_skb, info);

err1:
	nlmsg_free(resp_skb);
err0:
	return ret;
}

static u8 rmnet_shs_ngenl_process_flow_move_req(u16 move_dest_cpu, u16 move_curr_cpu,
						u32 flow_hash, u32 move_sugg_type)
{
	u8 rc = EINVAL;

	if (move_dest_cpu >= MAX_CPUS || move_curr_cpu >= MAX_CPUS) {
		rmnet_shs_mid_err[RMNET_SHS_MALFORM_MOVE]++;

		rc = EINVAL;
		goto err0;
	}

	if (move_sugg_type == RMNET_SHS_WQ_SUGG_LL_FLOW_CORE) {
		rmnet_shs_ll_flow_cpu = move_dest_cpu;
		trace_rmnet_shs_wq_high(RMNET_SHS_WQ_SHSUSR, RMNET_SHS_WQ_TRY_PASS,
					move_curr_cpu, move_dest_cpu,
					flow_hash, move_sugg_type, NULL, NULL);

		rc = 0;
		goto err0;
	}
	if (move_sugg_type == RMNET_SHS_WQ_SUGG_LL_PHY_CORE) {
		rmnet_shs_ll_phy_cpu = move_dest_cpu;
		trace_rmnet_shs_wq_high(RMNET_SHS_WQ_SHSUSR, RMNET_SHS_WQ_TRY_PASS,
					move_curr_cpu, move_dest_cpu,
					flow_hash, move_sugg_type, NULL, NULL);

		rc = 0;
		goto err0;
	}

	if (move_sugg_type == RMNET_SHS_WQ_SUGG_RMNET_TO_SILVER) {
		rmnet_shs_switch_reason[RMNET_SHS_PHY_SWITCH_GOLD_TO_S]++;

		/* Only drop to silver if given a gold core and phy core not already dropped*/
		if (!((1 << move_dest_cpu) & NONPERF_MASK)  ||
		    ((1 << rmnet_shs_cfg.phy_tcpu) & NONPERF_MASK )) {

			rc = EOPNOTSUPP;
			goto err0;
		}

		/* Dont move back down to core 1 if core 1 is reserved */
		if (((1 << move_dest_cpu) & rmnet_shs_halt_mask)) {
			rmnet_shs_switch_reason[RMNET_SHS_SUGG_R2S_FAIL1]++;

			rc = EOPNOTSUPP;
			goto err0;
		}

		rmnet_shs_cfg.phy_tcpu = move_dest_cpu;
		rcu_read_lock();
		rmnet_shs_switch_enable();
		rcu_read_unlock();

		rc = 0;
		goto err0;
	}

	if (move_sugg_type == RMNET_SHS_WQ_SUGG_RMNET_TO_GOLD) {
		rmnet_shs_switch_reason[RMNET_SHS_PHY_SWITCH_SILVER_TO_G]++;

		/* Only ramp to gold  if given a gold core and phy cpu is not already ramped*/
		if (!((1 << move_dest_cpu) & PERF_MASK)) {
			rc = EOPNOTSUPP;
			goto err0;
		}

		if (((1 << move_dest_cpu) & rmnet_shs_halt_mask)) {
			rmnet_shs_switch_reason[RMNET_SHS_SUGG_R2G_FAIL1]++;

			rc = EOPNOTSUPP;
			goto err0;
		}

		/* If dest is already current cpu exit */
		if ((rmnet_shs_cfg.phy_acpu) == move_dest_cpu &&
		    (rmnet_shs_cfg.phy_tcpu) == move_dest_cpu) {
			rc = 0;
			goto err0;
		}

		if (((1 << move_dest_cpu) & PERF_MASK) &&
		    ((1 << rmnet_shs_cfg.phy_acpu) & PERF_MASK))
			rmnet_shs_switch_reason[RMNET_SHS_RM2G_G2G_SWITCH]++;

		rmnet_shs_cfg.phy_tcpu = move_dest_cpu;
		rcu_read_lock();
		rmnet_shs_switch_enable();
		rcu_read_unlock();

		rc = 0;
		goto err0;
	}

	rc = rmnet_shs_wq_try_to_move_flow(move_curr_cpu, move_dest_cpu, flow_hash,
					   move_sugg_type);
	if (rc == 1) {
		trace_rmnet_shs_wq_high(RMNET_SHS_WQ_SHSUSR, RMNET_SHS_WQ_TRY_PASS,
					move_curr_cpu, move_dest_cpu,
					flow_hash, move_sugg_type, NULL, NULL);

		rc = 0;
	} else {
		trace_rmnet_shs_wq_high(RMNET_SHS_WQ_SHSUSR, RMNET_SHS_WQ_TRY_FAIL,
					move_curr_cpu, move_dest_cpu,
					flow_hash, move_sugg_type, NULL, NULL);

		rc = EOPNOTSUPP;
	}

err0:
	return rc;
}

int rmnet_shs_ngenl_cmd_flow_move_req_doit(struct sk_buff *skb, struct genl_info *info)
{
	struct nlattr *entry_attr;
	int rc = 0, rem_entries;
	u16 flow_count = 0;
	u8 *status_codes = NULL;
	int i = 0;
	int ret = 0;

	rc = rmnet_shs_ngenl_validate_flow_request(info, &flow_count);
	if (rc)
		goto err0;

	status_codes = kzalloc(flow_count * sizeof(u8), GFP_KERNEL);
	if (!status_codes) {
		rc = -ENOMEM;
		goto err0;
	}

	nla_for_each_nested(entry_attr, info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_LIST], rem_entries) {
		struct nlattr *flow_attrs[RMNET_SHS_NGENL_ATTR_MAX + 1];
		u16 move_dest_cpu = 0, move_curr_cpu = 0;
		u32 flow_hash = 0, move_sugg_type = 0;

		if (nla_type(entry_attr) != RMNET_SHS_NGENL_ATTR_FLOW_ENTRY) {
			pr_err("%s(): Expected flow entry attribute type %d, got %d\n",
				__func__, RMNET_SHS_NGENL_ATTR_FLOW_ENTRY, nla_type(entry_attr));
			ret = -EINVAL;
			goto err1;
		}

		rc = nla_parse_nested(flow_attrs, RMNET_SHS_NGENL_ATTR_MAX,
					entry_attr, rmnet_shs_ngenl_cmd_flow_move_req_policy, NULL);
		if (rc < 0) {
			pr_err("%s(): Failed to parse nested flow entry\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		if ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]) ||
		    (!flow_attrs[RMNET_SHS_NGENL_ATTR_MOVE_SUGG_TYPE]) ||
		    (!flow_attrs[RMNET_SHS_NGENL_ATTR_MOVE_CURR_CPU]) ||
		    (!flow_attrs[RMNET_SHS_NGENL_ATTR_MOVE_DEST_CPU])) {
			pr_err("%s(): Flow entry missing attributes\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		flow_hash = nla_get_u32(flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]);
		move_sugg_type = nla_get_u32(flow_attrs[RMNET_SHS_NGENL_ATTR_MOVE_SUGG_TYPE]);
		move_curr_cpu = nla_get_u16(flow_attrs[RMNET_SHS_NGENL_ATTR_MOVE_CURR_CPU]);
		move_dest_cpu = nla_get_u16(flow_attrs[RMNET_SHS_NGENL_ATTR_MOVE_DEST_CPU]);

		status_codes[i] = rmnet_shs_ngenl_process_flow_move_req(move_dest_cpu,
								       move_curr_cpu, flow_hash,
								       move_sugg_type);

		i++;
		if (i == flow_count)
			break;
	}

	ret = rmnet_shs_ngenl_prepare_response(info, flow_count,
					      RMNET_SHS_NGENL_CMD_FLOW_MOVE_RESP,
					      status_codes);

err1:
	kfree(status_codes);
err0:
	return ret;
}

int rmnet_shs_ngenl_cmd_flow_segmentation_req_doit(struct sk_buff *skb, struct genl_info *info)
{
	struct nlattr *entry_attr;
	int rc = 0, rem_entries;
	u16 flow_count = 0;
	u8 *status_codes = NULL;
	int i = 0;
	int ret = 0;

	rc = rmnet_shs_ngenl_validate_flow_request(info, &flow_count);
	if (rc)
		goto err0;

	status_codes = kzalloc(flow_count * sizeof(u8), GFP_KERNEL);
	if (!status_codes) {
		rc = -ENOMEM;
		goto err0;
	}

	nla_for_each_nested(entry_attr, info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_LIST], rem_entries) {
		struct nlattr *flow_attrs[RMNET_SHS_NGENL_ATTR_MAX + 1];
		u32 flow_hash = 0, segs_per_skb = 0;

		if (nla_type(entry_attr) != RMNET_SHS_NGENL_ATTR_FLOW_ENTRY) {
			pr_err("%s(): Expected flow entry attribute type %d, got %d\n",
				__func__, RMNET_SHS_NGENL_ATTR_FLOW_ENTRY, nla_type(entry_attr));
			ret = -EINVAL;
			goto err1;
		}

		rc = nla_parse_nested(flow_attrs, RMNET_SHS_NGENL_ATTR_MAX,
				      entry_attr, rmnet_shs_ngenl_cmd_flow_segmentation_req_policy,
				      NULL);
		if (rc < 0) {
			pr_err("%s(): Failed to parse nested flow entry\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		if ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]) ||
		    (!flow_attrs[RMNET_SHS_NGENL_ATTR_SEGS_PER_SKB])) {
			pr_err("%s(): Flow entry missing attributes\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		flow_hash = nla_get_u32(flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]);
		segs_per_skb = nla_get_u32(flow_attrs[RMNET_SHS_NGENL_ATTR_SEGS_PER_SKB]);

		status_codes[i] = rmnet_shs_wq_set_flow_segmentation(flow_hash, segs_per_skb);

		i++;
		if (i == flow_count)
			break;
	}

	ret = rmnet_shs_ngenl_prepare_response(info, flow_count,
					      RMNET_SHS_NGENL_CMD_FLOW_SEGMENTATION_RESP,
					      status_codes);

err1:
	kfree(status_codes);
err0:
	return ret;
}

int rmnet_shs_ngenl_cmd_quick_ack_req_doit(struct sk_buff *skb, struct genl_info *info)
{
	struct nlattr *entry_attr;
	int rc = 0, rem_entries;
	u16 flow_count = 0;
	u8 *status_codes = NULL;
	int i = 0;
	int ret = 0;

	rc = rmnet_shs_ngenl_validate_flow_request(info, &flow_count);
	if (rc)
		goto err0;

	status_codes = kzalloc(flow_count * sizeof(u8), GFP_KERNEL);
	if (!status_codes) {
		rc = -ENOMEM;
		goto err0;
	}

	nla_for_each_nested(entry_attr, info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_LIST], rem_entries) {
		struct nlattr *flow_attrs[RMNET_SHS_NGENL_ATTR_MAX + 1];
		u32 flow_hash = 0, ack_thresh = 0;

		if (nla_type(entry_attr) != RMNET_SHS_NGENL_ATTR_FLOW_ENTRY) {
			pr_err("%s(): Expected flow entry attribute type %d, got %d\n",
				__func__, RMNET_SHS_NGENL_ATTR_FLOW_ENTRY, nla_type(entry_attr));
			ret = -EINVAL;
			goto err1;
		}

		rc = nla_parse_nested(flow_attrs, RMNET_SHS_NGENL_ATTR_MAX,
				      entry_attr, rmnet_shs_ngenl_cmd_quick_ack_req_policy, NULL);
		if (rc < 0) {
			pr_err("%s(): Failed to parse nested flow entry\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		if ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]) ||
		    (!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_QUICK_ACK_THRESH])) {
			pr_err("%s(): Flow entry missing attributes\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		flow_hash = nla_get_u32(flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]);
		ack_thresh = nla_get_u32(flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_QUICK_ACK_THRESH]);
		status_codes[i] = rmnet_shs_wq_set_quickack_thresh(flow_hash, ack_thresh);

		i++;
		if (i == flow_count)
			break;
	}

	ret = rmnet_shs_ngenl_prepare_response(info, flow_count,
					       RMNET_SHS_NGENL_CMD_QUICK_ACK_RESP,
					       status_codes);

err1:
	kfree(status_codes);
err0:
	return ret;
}

int rmnet_shs_ngenl_cmd_boot_req_doit(struct sk_buff *skb, struct genl_info *info)
{
	struct nlattr *entry_attr;
	struct sk_buff *resp_skb;
	void *msg_head;
	int rc = 0, rem_entries, ret = 0;
	u32 feature_mask = 0, usr_version = 0, cpu_freq_boost_val = 0;
	u8 non_perf_mask = 0, cpu_count = 0;
	int i = 0;
	u8 status_code = 0;

	if ((!info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_FEATURE_MASK]) ||
 	    (!info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_NON_PERF_MASK]) ||
	    (!info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_USR_VERSION]) ||
	    (!info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_CPU_FREQ_BOOST_VAL]) ||
	    (!info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_CPU_COUNT]) ||
	    (!info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_CPU_FEATURE_LIST])) {
		pr_err("%s(): Message missing attributes\n", __func__);
		rc = -EINVAL;
		goto err0;
	}

	feature_mask = nla_get_u32(info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_FEATURE_MASK]);
	rmnet_shs_cfg.feature_mask = feature_mask;

	non_perf_mask = nla_get_u8(info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_NON_PERF_MASK]);
	rmnet_shs_cfg.non_perf_mask = non_perf_mask;

	usr_version = nla_get_u32(info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_USR_VERSION]);
	rmnet_shs_cfg.usr_version = usr_version;

	cpu_freq_boost_val = nla_get_u32(info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_CPU_FREQ_BOOST_VAL]);
	rmnet_shs_cfg.cpu_freq_boost_val = cpu_freq_boost_val;

	rmnet_shs_cfg.max_s_cores = hweight_long(non_perf_mask);
	rmnet_shs_cfg.perf_mask = ~rmnet_shs_cfg.non_perf_mask;

	cpu_count = nla_get_u8(info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_CPU_COUNT]);

	nla_for_each_nested(entry_attr, info->attrs[RMNET_SHS_NGENL_ATTR_BOOT_CPU_FEATURE_LIST], rem_entries) {
		struct nlattr *cpu_attrs[RMNET_SHS_NGENL_ATTR_MAX + 1];
		u32 rx_min_pps_thresh = 0, rx_max_pps_thresh = 0;

		if (nla_type(entry_attr) != RMNET_SHS_NGENL_ATTR_BOOT_CPU_FEATURE_ENTRY) {
			pr_err("%s(): Expected cpu entry attribute type %d, got %d\n",
				__func__, RMNET_SHS_NGENL_ATTR_BOOT_CPU_FEATURE_ENTRY, nla_type(entry_attr));
			ret = -EINVAL;
			goto err0;
		}

		rc = nla_parse_nested(cpu_attrs, RMNET_SHS_NGENL_ATTR_MAX,
					entry_attr, rmnet_shs_ngenl_cmd_boot_req_policy, NULL);
		if (rc < 0) {
			pr_err("%s(): Failed to parse nested cpu entry\n", __func__);
			ret = -EINVAL;
			goto err0;
		}

		if ((!cpu_attrs[RMNET_SHS_NGENL_ATTR_BOOT_RX_MIN_PPS_THRESH]) ||
		    (!cpu_attrs[RMNET_SHS_NGENL_ATTR_BOOT_RX_MAX_PPS_THRESH])) {
			pr_err("%s(): CPU entry missing attributes\n", __func__);
			ret = -EINVAL;
			goto err0;
		}

		rx_min_pps_thresh = nla_get_u32(cpu_attrs[RMNET_SHS_NGENL_ATTR_BOOT_RX_MIN_PPS_THRESH]);
		rx_max_pps_thresh = nla_get_u32(cpu_attrs[RMNET_SHS_NGENL_ATTR_BOOT_RX_MAX_PPS_THRESH]);

		rmnet_shs_cpu_rx_min_pps_thresh[i] = rx_min_pps_thresh;
		rmnet_shs_cpu_rx_max_pps_thresh[i] = rx_max_pps_thresh;

		i++;
		if (i == MAX_CPUS)
			break;
	}

	resp_skb = genlmsg_new(NLMSG_GOODSIZE, GFP_KERNEL);
	if (!resp_skb) {
		ret = -ENOMEM;
		goto err0;
	}

	msg_head = genlmsg_put(resp_skb, info->snd_portid, info->snd_seq, &rmnet_shs_ngenl_family,
			       0, RMNET_SHS_NGENL_CMD_BOOT_RESP);
	if (!msg_head) {
		ret = -EMSGSIZE;
		goto err1;
	}

	rc = nla_put_u8(resp_skb, RMNET_SHS_NGENL_ATTR_OP_STATUS_CODE, status_code);
	if (rc) {
		ret = -EMSGSIZE;
		goto err1;
	}

	genlmsg_end(resp_skb, msg_head);
	return genlmsg_reply(resp_skb, info);

err1:
	nlmsg_free(resp_skb);
err0:
	return ret;
}

int rmnet_shs_ngenl_cmd_phy_change(struct sk_buff *skb, struct genl_info *info)
{
	struct sk_buff *resp_skb = NULL;
	u8 old_cpu = 0, new_cpu = 0;
	void *msg_head = NULL;
	u8 status_code = 0;
	int rc = 0;

	if ((!info->attrs[RMNET_SHS_NGENL_ATTR_PHY_OLD_CPU]) ||
	    (!info->attrs[RMNET_SHS_NGENL_ATTR_PHY_NEW_CPU])) {
		pr_err("%s(): Missing CPU attributes\n", __func__);
		return -EINVAL;
	}

	old_cpu = nla_get_u8(info->attrs[RMNET_SHS_NGENL_ATTR_PHY_OLD_CPU]);
	new_cpu = nla_get_u8(info->attrs[RMNET_SHS_NGENL_ATTR_PHY_NEW_CPU]);

	if ((old_cpu == rmnet_shs_cfg.phy_tcpu) || (new_cpu == rmnet_shs_cfg.phy_tcpu) ||
	    (old_cpu == new_cpu))  {
		pr_err("%s(): Invalid CPU attribute combinations\n", __func__);
		return -EINVAL;
	}

	resp_skb = genlmsg_new(NLMSG_GOODSIZE, GFP_KERNEL);
	if (!resp_skb)
		return -ENOMEM;

	msg_head = genlmsg_put(resp_skb, info->snd_portid, info->snd_seq,
			       &rmnet_shs_ngenl_family, 0,
			       RMNET_SHS_NGENL_CMD_PHY_CHANGE_RESP);
	if (!msg_head) {
		nlmsg_free(resp_skb);
		return -EMSGSIZE;
	}

	rc = nla_put_u8(resp_skb, RMNET_SHS_NGENL_ATTR_OP_STATUS_CODE,
			status_code);
	if (rc) {
		nlmsg_free(resp_skb);
		return -EMSGSIZE;
	}

	genlmsg_end(resp_skb, msg_head);

	rmnet_shs_cfg.phy_tcpu = new_cpu;
	rcu_read_lock();
	rmnet_shs_switch_enable();
	rcu_read_unlock();

	return genlmsg_reply(resp_skb, info);
}

int rmnet_shs_ngenl_cmd_flow_cleanup_req_doit(struct sk_buff *skb, struct genl_info *info)
{
	struct nlattr *entry_attr;
	int rc = 0, rem_entries;
	u16 flow_count = 0;
	u8 *status_codes = NULL;
	int i = 0;
	int ret = 0;

	rc = rmnet_shs_ngenl_validate_flow_request(info, &flow_count);
	if (rc)
		goto err0;

	status_codes = kzalloc(flow_count * sizeof(u8), GFP_KERNEL);
	if (!status_codes) {
		rc = -ENOMEM;
		goto err0;
	}

	nla_for_each_nested(entry_attr, info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_LIST], rem_entries) {
		struct nlattr *flow_attrs[RMNET_SHS_NGENL_ATTR_MAX + 1];
		u32 flow_hash = 0;

		if (nla_type(entry_attr) != RMNET_SHS_NGENL_ATTR_FLOW_ENTRY) {
			pr_err("%s(): Expected flow entry attribute type %d, got %d\n",
				__func__, RMNET_SHS_NGENL_ATTR_FLOW_ENTRY, nla_type(entry_attr));
			ret = -EINVAL;
			goto err1;
		}

		rc = nla_parse_nested(flow_attrs, RMNET_SHS_NGENL_ATTR_MAX,
				      entry_attr, rmnet_shs_ngenl_cmd_flow_cleanup_req_policy,
				      NULL);
		if (rc < 0) {
			pr_err("%s(): Failed to parse nested flow entry\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		if (!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]) {
			pr_err("%s(): Flow entry missing attributes\n", __func__);
			ret = -EINVAL;
			goto err1;
		}

		flow_hash = nla_get_u32(flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_HASH]);

		rmnet_shs_wq_cleanup_hash_tbl(1, flow_hash);

		status_codes[i] = 0;

		i++;
		if (i == flow_count)
			break;
	}

	ret = rmnet_shs_ngenl_prepare_response(info, flow_count,
					       RMNET_SHS_NGENL_CMD_FLOW_CLEANUP_RESP,
					       status_codes);

err1:
	kfree(status_codes);
err0:
	return ret;
}

static void rmnet_shs_ngenl_fill_ll_flow_info(struct nlattr **attrs,
					      struct rmnet_shs_wq_flow_info *flow)
{
	memset(flow, 0, sizeof(struct rmnet_shs_wq_flow_info));

	flow->opcode = nla_get_u8(attrs[RMNET_SHS_NGENL_ATTR_FLOW_LL]);
	flow->ip_version = nla_get_u8(attrs[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]);
	flow->timeout = nla_get_u8(attrs[RMNET_SHS_NGENL_ATTR_FLOW_TIMEOUT]);

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_TRANS_PROTO]) {
		flow->proto = nla_get_u8(attrs[RMNET_SHS_NGENL_ATTR_FLOW_TRANS_PROTO]);
		flow->proto_valid = 1;
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_SPORT]) {
		flow->src_port = nla_get_u16(attrs[RMNET_SHS_NGENL_ATTR_FLOW_SPORT]);
		flow->src_port_valid = 1;
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_SPORT_MAX])
		flow->src_port_max = nla_get_u16(attrs[RMNET_SHS_NGENL_ATTR_FLOW_SPORT_MAX]);

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_DPORT]) {
		flow->dest_port = nla_get_u16(attrs[RMNET_SHS_NGENL_ATTR_FLOW_DPORT]);
		flow->dest_port_valid = 1;
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_DPORT_MAX])
		flow->dest_port_max = nla_get_u16(attrs[RMNET_SHS_NGENL_ATTR_FLOW_DPORT_MAX]);

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]) {
		if (nla_get_u8(attrs[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]) == AF_INET)
			flow->ip_version = 4;
		else if (nla_get_u8(attrs[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]) == AF_INET6)
			flow->ip_version = 6;
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4]) {
		flow->src_ip_addr.saddr = nla_get_u32(attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4]);
		flow->src_addr_valid = 1;
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4_MASK])
		flow->src_ip_addr_mask.mask = nla_get_u32(
						attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4_MASK]);

	if ((flow->src_addr_valid) && (flow->ip_version == 4) && (!flow->src_ip_addr_mask.mask))
		flow->src_ip_addr_mask.mask = 0xFFFFFFFF;

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4]) {
		flow->dest_ip_addr.daddr = nla_get_u32(attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4]);
		flow->dest_addr_valid = 1;
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4_MASK])
		flow->dest_ip_addr_mask.mask = nla_get_u32(
						attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4_MASK]);

	if ((flow->dest_addr_valid) && (flow->ip_version == 4) && (!flow->dest_ip_addr_mask.mask))
		flow->dest_ip_addr_mask.mask = 0xFFFFFFFF;

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6]) {
		if (nla_len(attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6]) == sizeof(struct in6_addr)) {
			memcpy(&flow->src_ip_addr.v6_saddr,
			       nla_data(attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6]),
			       sizeof(struct in6_addr));
			flow->src_addr_valid = 1;
		}
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6_MASK]) {
		if (nla_len(attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6_MASK]) ==
		    sizeof(struct in6_addr)) {
			memcpy(&flow->src_ip_addr_mask.v6_mask,
			       nla_data(attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6_MASK]),
			       sizeof(struct in6_addr));
		}
	}

	if ((flow->src_addr_valid) && (flow->ip_version == 6) &&
	    (ipv6_addr_any(&flow->src_ip_addr_mask.v6_mask)))
		ipv6_addr_set(&flow->src_ip_addr_mask.v6_mask, 0xFFFFFFFF, 0xFFFFFFFF,
			      0xFFFFFFFF, 0xFFFFFFFF);

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6]) {
		if (nla_len(attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6]) == sizeof(struct in6_addr)) {
			memcpy(&flow->dest_ip_addr.v6_daddr,
			       nla_data(attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6]),
			       sizeof(struct in6_addr));
			flow->dest_addr_valid = 1;
		}
	}

	if (attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6_MASK]) {
		if (nla_len(attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6_MASK]) ==
		    sizeof(struct in6_addr)) {
			memcpy(&flow->dest_ip_addr_mask.v6_mask,
			       nla_data(attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6_MASK]),
			       sizeof(struct in6_addr));
		}
	}

	if ((flow->dest_addr_valid) && (flow->ip_version == 6) &&
	    (ipv6_addr_any(&flow->dest_ip_addr_mask.v6_mask)))
		ipv6_addr_set(&flow->dest_ip_addr_mask.v6_mask, 0xFFFFFFFF, 0xFFFFFFFF,
			      0xFFFFFFFF, 0xFFFFFFFF);
}

int rmnet_shs_ngenl_cmd_flow_ll_req_doit(struct sk_buff *skb, struct genl_info *info)
{
	struct nlattr *entry_attr;
	int rc = 0, rem_entries;
	u16 flow_count = 0;
	u8 *status_codes = NULL;
	int i = 0;
	int ret = 0;

	rc = rmnet_shs_ngenl_validate_flow_request(info, &flow_count);
	if (rc)
		goto err0;

	status_codes = kzalloc(flow_count * sizeof(u8), GFP_KERNEL);
	if (!status_codes) {
		rc = -ENOMEM;
		goto err0;
	}

	nla_for_each_nested(entry_attr, info->attrs[RMNET_SHS_NGENL_ATTR_FLOW_LIST], rem_entries) {
		struct nlattr *flow_attrs[RMNET_SHS_NGENL_ATTR_MAX + 1];
		struct rmnet_shs_wq_flow_node *flow_node = NULL;
		struct rmnet_shs_wq_flow_info flow_info;

		if (nla_type(entry_attr) != RMNET_SHS_NGENL_ATTR_FLOW_ENTRY) {
			pr_err("%s(): Expected flow entry attribute type %d, got %d\n",
				__func__, RMNET_SHS_NGENL_ATTR_FLOW_ENTRY, nla_type(entry_attr));
			status_codes[i] = EINVAL;
			goto err1;
		}

		rc = nla_parse_nested(flow_attrs, RMNET_SHS_NGENL_ATTR_MAX,
				      entry_attr, rmnet_shs_ngenl_cmd_flow_ll_req_policy, NULL);
		if (rc < 0) {
			pr_err("%s(): Failed to parse nested flow entry\n", __func__);
			status_codes[i] = EINVAL;
			goto err1;
		}

		if ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_LL]) ||
		    (!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]) ||
		    (!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_TIMEOUT])) {
			pr_err("%s(): Flow entry missing attributes\n", __func__);
			status_codes[i] = EINVAL;
			goto err1;
		}

		if (((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SPORT]) &&
		    (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SPORT_MAX])) ||
		    ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DPORT]) &&
		    (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DPORT_MAX]))) {
			pr_err("%s(): Invalid port range combination\n", __func__);
			status_codes[i] = EINVAL;
			goto err1;
		}

		if (((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4]) &&
		     (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4_MASK])) ||
		    ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4]) &&
		     (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4_MASK])) ||
		    ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6]) &&
		     (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6_MASK])) ||
		    ((!flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6]) &&
		     (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6_MASK]))) {
			pr_err("%s(): Invalid address and mask combination\n", __func__);
			status_codes[i] = EINVAL;
			goto err1;
		}

		if (((nla_get_u8(flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]) == AF_INET) &&
		     (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6] ||
		      flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6] ||
		      flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR6_MASK] ||
		      flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR6_MASK])) ||
		    ((nla_get_u8(flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_IP_FAMILY]) == AF_INET6) &&
		     (flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4] ||
		      flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4] ||
		      flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_SADDR4_MASK] ||
		      flow_attrs[RMNET_SHS_NGENL_ATTR_FLOW_DADDR4_MASK]))) {
			pr_err("%s(): Invalid IP family and address combination\n", __func__);
			status_codes[i] = EINVAL;
			goto err1;
		}

		rmnet_shs_ngenl_fill_ll_flow_info(flow_attrs, &flow_info);

		flow_node = kzalloc(sizeof(struct rmnet_shs_wq_flow_node), GFP_ATOMIC);
		if (!flow_node) {
			pr_err("%s(): Failed to allocate flow entry\n", __func__);
			status_codes[i] = ENOMEM;
			goto err1;
		}

		flow_node->info = flow_info;
		if (flow_node->info.opcode == RMNET_SHS_LL_OPCODE_ADD)
			rmnet_shs_add_llflow(flow_node);
		else if (flow_node->info.opcode == RMNET_SHS_LL_OPCODE_DEL)
			rmnet_shs_remove_llflow(flow_node);

		status_codes[i] = 0;

err1:
		i++;
		if (i == flow_count)
			break;
	}

	ret = rmnet_shs_ngenl_prepare_response(info, flow_count,
					      RMNET_SHS_NGENL_CMD_FLOW_LL_RESP,
					      status_codes);

	kfree(status_codes);
err0:
	return ret;
}

int rmnet_shs_ngenl_register(void)
{
	struct page *page = NULL;
	int rc = 0;

	page = __dev_alloc_pages(GFP_ATOMIC,
				 get_order(RMNET_SHS_NGENL_CMD_FLOW_LIST_IND_SIZE));
	if (!page) {
		pr_err("%s(): Could not allocate page of size %u order %u\n",
		       __func__, RMNET_SHS_NGENL_CMD_FLOW_LIST_IND_SIZE,
		       get_order(RMNET_SHS_NGENL_CMD_FLOW_LIST_IND_SIZE));
		rc = -ENOMEM;
		goto err0;
	}

	rmnet_shs_ngenl_cmd_flow_list_ind_page = page;

	rc = genl_register_family(&rmnet_shs_ngenl_family);
	if (rc) {
		pr_err("%s(): Failed to register genl family with error %d\n", __func__, rc);
		goto err1;
	}

	rmnet_module_hook_register(rmnet_shs_ngenl_module_hooks,
				   ARRAY_SIZE(rmnet_shs_ngenl_module_hooks));

	goto err0;

err1:
	put_page(rmnet_shs_ngenl_cmd_flow_list_ind_page);
err0:
	return rc;
}

void rmnet_shs_ngenl_unregister(void)
{
	rmnet_module_hook_unregister(rmnet_shs_ngenl_module_hooks,
				     ARRAY_SIZE(rmnet_shs_ngenl_module_hooks));

	put_page(rmnet_shs_ngenl_cmd_flow_list_ind_page);
	genl_unregister_family(&rmnet_shs_ngenl_family);
}

MODULE_LICENSE("GPL v2");

# SPDX-License-Identifier: GPL-2.0-only

obj-m += synx-impl.o
obj-m += synx/ipclite.o
synx-impl-objs := synx/synx.o synx/synx_util.o synx/synx_debugfs.o synx/synx_global.o
synx-impl-$(CONFIG_DEBUG_FS) += synx/synx_debugfs_util.o
obj-m += test/ipclite_test.o

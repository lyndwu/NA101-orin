#
# Copyright (c) 2024, MediaTek Inc. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

LOCAL_DIR := $(call GET_LOCAL_DIR)

MODULE := gicv4
LOCAL_SRCS-y := $(LOCAL_DIR)/mt_gic_v4.c
LOCAL_SRCS-y += $(LOCAL_DIR)/mt_fiq_glue.c


PLAT_INCLUDES += -I${LOCAL_DIR} \
		-Iinclude/plat/common/ \

$(eval $(call MAKE_MODULE,$(MODULE),$(LOCAL_SRCS-y),$(MTK_BL)))

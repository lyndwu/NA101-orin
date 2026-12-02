# SPDX-FileCopyrightText: Copyright (c) 2025 NVIDIA Corporation & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause

BINARY=bc50d971-d4c9-42c4-82cb-343fb7f37896

CFG_TA_DEBUG		?= n
CFG_TEE_TA_LOG_LEVEL	?= 0

-include $(TA_DEV_KIT_DIR)/mk/ta_dev_kit.mk

ifeq ($(wildcard $(TA_DEV_KIT_DIR)/mk/ta_dev_kit.mk), )
clean:
	@echo 'Note: $$(TA_DEV_KIT_DIR)/mk/ta_dev_kit.mk not found, cannot clean TA'
endif

ifeq ($(wildcard $(CFG_MS_TPM_20_REF)),)
ifneq ($(MAKECMDGOALS),clean)
$(error CFG_MS_TPM_20_REF not supplied or invalid)
endif
endif

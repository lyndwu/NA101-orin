// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <types_ext.h>
#include <tee_api_types.h>
#include <trace.h>
#include <kernel/tee_common_otp.h>
#include <drivers/tegra/tegra_fuse.h>
#include <drivers/tegra/tegra_se_aes.h>
#include <drivers/tegra/tegra_se_keyslot.h>
#include <drivers/tegra/tegra_se_kdf.h>
#include <tegra_se_ccc_aes.h>
#include <tegra_se_driver_aes.h>

#define HUK_RK_MANIFEST KEYSIZE_256_TZ_HMAC_MANIFEST

/* HUK */
static uint8_t *HUK = NULL;

/* Override the weak tee_otp_get_hw_unique_key */
TEE_Result tee_otp_get_hw_unique_key(struct tee_hw_unique_key *hwkey)
{
	if (!HUK) {
		EMSG("HW Unique key is not ready.");
		return TEE_ERROR_SECURITY;
	}

	memcpy(hwkey->data, HUK, HW_UNIQUE_KEY_LENGTH);
	return TEE_SUCCESS;
}

TEE_Result tegra_huk_init(void)
{
	TEE_Result rc = TEE_SUCCESS;
	fuse_ecid_t *ecid;
	char ecid_str[33] = {0};

	ecid = tegra_fuse_get_ecid();
	if (ecid == NULL) {
		rc = TEE_ERROR_NO_DATA;
		goto out;
	}

	snprintf(ecid_str, sizeof(ecid_str), "%08x%08x%08x%08x",
		 ecid->ecid[3], ecid->ecid[2], ecid->ecid[1], ecid->ecid[0]);

	/* Derive HUK_RK from TZ_RK */
	rc = se_nist_sp_800_108_hmac_kdf_to_keyslot(SE_AES_KEYSLOT_TZ_RK,
						    "TEGRA_HUK_RK_LABEL",
						    strlen("TEGRA_HUK_RK_LABEL"),
						    ecid_str, strlen(ecid_str),
						    HUK_RK_MANIFEST,
						    SE_AES_KEYSLOT_HUK_RK);

	if (rc != TEE_SUCCESS) {
		EMSG("%s: Failed to derive huk root key (%x)", __func__, rc);
		goto out;
	}

	HUK = calloc(HW_UNIQUE_KEY_LENGTH, sizeof(uint8_t));
	if (HUK == NULL) {
		rc = TEE_ERROR_OUT_OF_MEMORY;
		goto out;
	}

	/* Derive HUK from HUK_RK */
	rc = se_nist_sp_800_108_hmac_kdf_to_memory(SE_AES_KEYSLOT_HUK_RK,
						   TEGRA_SE_KEY_256_SIZE,
						   "TEGRA_HUK_LABEL",
						   strlen("TEGRA_HUK_LABEL"),
						   "TEGRA_HUK_CONTEXT",
						   strlen("TEGRA_HUK_CONTEXT"),
						   HW_UNIQUE_KEY_LENGTH,
						   HUK);
	if (rc != TEE_SUCCESS) {
		EMSG("%s: Failed to derive huk (%x)", __func__, rc);
		goto out;
	} else {
		IMSG("Tegra HUK generated successfully.");
	}

out:
	if (rc != TEE_SUCCESS) {
		if (HUK) {
			memset(HUK, 0, HW_UNIQUE_KEY_LENGTH);
			free(HUK);
			HUK = NULL;
		}
	}

	return rc;
}

/*
 * Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TEGRA_SIVC_H
#define TEGRA_SIVC_H

#include <stdbool.h>
#include <stdint.h>
#include <tegra_def.h>
#include <utils_def.h>

#define TEGRA_HSP_MBOX_ADDR		(TEGRA_ATF_FSI_MBOX_BASE)

#define FSI_TZ_MSG_ERROR_REPORT		U(0x41544645)	/* ASCII: ATFE */

#define FSI_HSP_MBOX_TYPE1_TAG_OFFSET	U(0x40)
#define FSI_HSP_MBOX_TYPE1_DATA_OFFSET	U(0x48)

#define FSI_TZ_MSG_STOP_PATROLLING	U(0x48535353)	/* ASCII: HSSS */
#define FSI_TZ_MSG_HSS_IS_IDLE		U(0x48535343)	/* ASCII: HSSC */
#define FSI_MBOX_ACK_TIMEOUT_MAX_USEC	U(1000000)

#define SIVC_FATAL_ERROR		U(0x55aaaa55)
#define SIVC_NON_FATAL_ERROR		U(0xaa5555aa)

#define SIVC_CARVEOUT_SIZE		0x10000U
#define SIVC_CORE_QUEUES_SIZE		0x1000U
#define SIVC_DATA_SIZE			0x10U
#define SIVC_FRAME_SIZE			64U
#define SIVC_FATAL_QUEUE_TX_SIZE	0x300U
#define SIVC_FATAL_QUEUE_SIZE		0x600U
#define SIVC_NON_FATAL_QUEUE_TX_SIZE	0x480U
#define SIVC_NON_FATAL_QUEUE_SIZE	0x900U
#define FATAL_QUEUE_NFRAMES		8U
#define NON_FATAL_QUEUE_NFRAMES		16U

#define SIVC_FATAL_QUEUE_OFFSET		0x0U
#define SIVC_NON_FATAL_QUEUE_OFFSET	SIVC_FATAL_QUEUE_OFFSET	\
						+ SIVC_FATAL_QUEUE_SIZE

/* Error reporting frame to be written into GSC */

typedef uint32_t tegra_sivc_errorcode_t;
typedef uint32_t tegra_sivc_errorattribute_t;
typedef uint16_t tegra_sivc_reporterid_t;

typedef struct tegra_sivc_error_frame {
	tegra_sivc_errorcode_t		errorcode;
	tegra_sivc_errorattribute_t	error_attribute;
	uint32_t			timestamp;
	tegra_sivc_reporterid_t		reporterid;
} tegra_sivc_error_frame_t;

int32_t tegra_sivc_read(void* buf, uint32_t size, uint32_t flag, uint32_t cpu);
int32_t tegra_sivc_write(const void* buf, uint32_t flag, uint32_t cpu);

/*
 * Function to check the sivc is inited or not
 */
bool tegra_sivc_is_initialized(void);

/*
 * Function to check the FSI firmware is exist or not
 */
bool tegra_fsi_fw_is_loaded(void);

#endif /* TEGRA_SIVC_H */

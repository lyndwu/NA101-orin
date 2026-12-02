#
# Copyright (c) 2019-2024, NVIDIA Corporation. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

TZVAULTD_OTHER_WORLD_FIQ_HANDLING	?= 0
TZVAULTD_FIQ_LPI_EXTENSION		?= 0
$(eval $(call add_define,TZVAULTD_OTHER_WORLD_FIQ_HANDLING))
$(eval $(call add_define,TZVAULTD_FIQ_LPI_EXTENSION))

SPD_INCLUDES		:=	-Iinclude/bl32/payloads

SPD_SOURCES		:=	services/spd/tzvaultd/tzvaultd_helpers.S	\
				services/spd/tzvaultd/tzvaultd_main.c

ifeq (${TZVAULTD_OTHER_WORLD_FIQ_HANDLING}, 1)
SPD_SOURCES		+=	services/spd/tzvaultd/tzvaultd_fiq_handler.c
endif

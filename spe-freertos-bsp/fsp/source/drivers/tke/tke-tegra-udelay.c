/*
 * SPDX-FileCopyrightText: Copyright (c) 2015-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

/* Compiler headers */
#include <stdint.h>                     // for uint64_t
#include <stdbool.h>                    // for bool

/* Early FSP headers */
#include <misc/ct-assert.h>             // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <osa/rtos-task.h>              // for rtosTaskIsSchedulerStarted
#include <cpu/barriers.h>               // for barrier_compiler, FSP__ARM__COMMON_...
#include <delay/delay.h>                // for FSP__DELAY__DELAY_H, get_time_delta_us
#include <irq/safe-irqs.h>              // for in_critical, in_interrupt
#include <misc/macros.h>                // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <tke/tke-tegra.h>              // for tegra_tke_get_elapsed_usecs64, tegr...

/*
 * Compile-time check for FSP header files
 *   Each FSP header file contains a signature unique to that file, and the
 *   FSP project.  The CT_ASSERT macro (contained in misc/ct-assert.h) can
 *   check for this signature.  If it does not exist, then the build will
 *   abort.
 *
 *   This is a trap for projects which have their own include files of the
 *   same names, but different contents.  This trap ensures that only the
 *   files from the FSP project, are built into the FSP source code.
 */
CT_ASSERT(FSP__OSA__RTOS_TASK_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__BARRIERS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__DELAY__DELAY_H, "Header file missing or invalid.")
CT_ASSERT(FSP__IRQ__SAFE_IRQS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__TKE__TKE_TEGRA_H, "Header file missing or invalid.")

void udelay(uint64_t delay_us)
{
        bool cant_yield;
        uint64_t start = tegra_tke_get_tsc64();

        cant_yield = in_interrupt();
        if (!cant_yield) {
                /* xTaskGetSchedulerState can't be called from an ISR */
                cant_yield = (!rtosTaskIsSchedulerStarted()) || in_critical();
        }

        while ((tegra_tke_get_elapsed_usecs64(start)) <= delay_us) {
                if (cant_yield) {
                        barrier_compiler();
                } else {
                        rtosTaskYield();
                }
        }
}

uint64_t get_time_ticks(void)
{
        return tegra_tke_get_elapsed_usecs64(0ULL);
}

uint64_t get_time_delta_us(uint64_t ticks_start)
{
        return tegra_tke_get_elapsed_usecs64(ticks_start);
}

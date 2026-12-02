/*
 * SPDX-FileCopyrightText: Copyright (c) 2019-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef WATCHDOG__WATCHDOG_STATISTICS_H
#define WATCHDOG__WATCHDOG_STATISTICS_H
#define FSP__WATCHDOG__WATCHDOG_STATISTICS_H                 1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */

/* Module-specific FSP headers */

/**
 * @file watchdog-statistics.h
 * @brief Definitions for Watchdog Statistics
 */

/**
 * @brief Number of watchdog histogram buckets
 *
 * This is defined as a constant but all of the code really assumes
 * that the histogram is decimal based.
 */
#define WATCHDOG_STATS_NUM_BUCKETS      10U

/**
 * @brief Watchdog Task Statistics Structure
 *
 * This structure is a general statistics structure that if
 * necessary can be used to track multiple different sets of
 * statistics for a watchdog monitored task. Currently this
 * structure is only used to track the statistics of when a task
 * is processing and item (e.g. between WatchdogTaskStartItem
 * and WatchdogTaskCompleteItem).
 *
 * ``count``: Number of times that a WatchdogTaskStartItem and
 *            WatchdogTaskCompleteItem pair have successfully
 *            been performed within the task.
 *
 * ``accumulatedTime``: The total accumulated time that the
 *                      task has executed between all instances
 *                      of WatchdogTaskStartItem and
 *                      WatchdogTaskCompleteItem.
 *
 * ``minTime``: The minimum amount of time the task has spent executing
 *              between WatchdogTaskStartItem and
 *              WatchdogTaskCompleteItem.
 *
 * ``maxTime``: The maximum amount of time the task has spent
 *              executing between WatchdogTaskStartItem and
 *              WatchdogTaskCompleteItem.
 *
 * ``histogram``: This collects the amount of time the task has spent
 *                executing between WatchdogTaskStartItem and
 *                WatchdogTaskCompleteItem into "buckets" so as to allow
 *                for some insight into how the execution time is
 *                distributed.
 *                The histogram structure itself is not an indication of time.
 *                Rather it is a set of counters. So when the execution time
 *                falls into a "bucket" the counter for that bucket is
 *                incremented by 1.
 *                The formula for determining which bucket is used is
 *                determined by:
 *                index = (WATCHDOG_STATS_NUM_BUCKETS * deltaT) /
 *                taskMaxTimeout
 *
 */
typedef struct {
    uint64_t            count;
    uint64_t            accumulatedTime;
    uint64_t            minTime;
    uint64_t            maxTime;
    uint64_t            histogram[WATCHDOG_STATS_NUM_BUCKETS];
} WatchdogStatistics;

/**
 * @brief Watchdog Task Statistics Structure
 *
 * This is the structure that tracks all of the statistics for a
 * watchdog monitored task. * ``hw_period``: milliseconds for
 * WDT timeout.
 *
 * ``maxItemsInQueue``: Tracks the maximum number of times that
 *                      WatchdogAddItem has been called before a
 *                      call to WatchdogTaskStartItem is made.
 *
 * ``itemStats``: Structure containing the statistics about the
 *                operation of WatchdogTaskStartItem and
 *                WatchdogTaskCompleteItem.
 *
 */
typedef struct {
    uint64_t            maxItemsInQueue;
    WatchdogStatistics  itemStats;
} WatchdogTaskStatistics;

#endif

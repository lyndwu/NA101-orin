/*
 * SPDX-FileCopyrightText: Copyright (c) 2021-2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef GPIO_TEGRA_H
#define GPIO_TEGRA_H
#define FSP__PROCESSOR__GPIO_TEGRA_H                  1

#include <processor/tegra-gpio-hw.h>            // for #define MAX_GPIO_CONTROLLERS
#include <gpio/tegra-gpio-priv.h>       // for struct tegra_gpio_id

/* DCE GPIO ID */
extern struct tegra_gpio_id * tegra_gpio_id_aon[MAX_GPIO_CONTROLLERS];

#endif

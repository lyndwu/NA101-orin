/*
 * Copyright (c) 2023, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef UTC_H
#define UTC_H

#include <stdint.h>

#include <drivers/console.h>

/*
 * Initialize a new utc console instance and register it with the console
 * framework. The |console| pointer must point to storage that will be valid
 * for the lifetime of the console, such as a global or static local variable.
 * Its contents will be reinitialized from scratch.
 */
int console_utc_register(console_t *console);

#endif /* UTC_H */

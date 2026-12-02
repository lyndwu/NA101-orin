/*
 * Copyright (c) 2013-2019, ARM Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <utils_def.h>

void *memchr(const void *src, int c, size_t len)
{
	const uint8_t *s = src;

	for (size_t i = 0; i < len; i++) {
		if (s[i] == i32_to_u8(c)) {
			return (void *)(uint8_t *)(uintptr_t)&s[i];
		}
	}

	return NULL;
}

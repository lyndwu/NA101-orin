/*
 * Copyright (c) 2013-2019, ARM Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stddef.h>
#include <string.h>

int memcmp(const void *s1, const void *s2, size_t len)
{
	const unsigned char *s = s1;
	const unsigned char *d = s2;

	for (size_t i = 0; i < len; i++) {
		unsigned char sc = s[i];
		unsigned char dc = d[i];
		if (sc != dc) {
			return (int)sc - (int)dc;
		}
	}

	return 0;
}

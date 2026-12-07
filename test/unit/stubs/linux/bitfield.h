/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Stub linux/bitfield.h: FIELD_GET(), FIELD_PREP() and FIELD_MAX() for
 * constant, contiguous masks, without the kernel's build-time checks.
 */
#ifndef _STUB_LINUX_BITFIELD_H
#define _STUB_LINUX_BITFIELD_H

#include <linux/types.h>

#define __bf_shf(x)		__builtin_ctzll(x)

#define FIELD_MAX(_mask)	((typeof(_mask))((_mask) >> __bf_shf(_mask)))
#define FIELD_PREP(_mask, _val) \
	((typeof(_mask))(((typeof(_mask))(_val) << __bf_shf(_mask)) & (_mask)))
#define FIELD_GET(_mask, _reg) \
	((typeof(_mask))(((_reg) & (_mask)) >> __bf_shf(_mask)))

#endif /* _STUB_LINUX_BITFIELD_H */

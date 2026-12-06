//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef BYTE_ORDER_H
#define BYTE_ORDER_H

#pragma once

#include "platform.h"
#include <string.h>

#if !defined(__BYTE_ORDER__) || !defined(__ORDER_BIG_ENDIAN__)
#error "The compiler does not define __BYTE_ORDER__"
#endif // !defined(__BYTE_ORDER__) || !defined(__ORDER_BIG_ENDIAN__)

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
static const bool s_IsBigEndianHost = true;
#else // __BYTE_ORDER__ != __ORDER_BIG_ENDIAN__
static const bool s_IsBigEndianHost = false;
#endif // __BYTE_ORDER__ != __ORDER_BIG_ENDIAN__

static inline uint16 SwapUint16(uint16 value)
{
	return uint16((value >> 8) | (value << 8));
}

static inline uint32 SwapUint32(uint32 value)
{
	return (value >> 24) |
		((value >> 8) & 0x0000ff00u) |
		((value << 8) & 0x00ff0000u) |
		(value << 24);
}

static inline void SwapUint16InPlace(uint8* pData)
{
	uint16 value;
	memcpy(&value, pData, sizeof(value));
	value = SwapUint16(value);
	memcpy(pData, &value, sizeof(value));
}

static inline void SwapUint32InPlace(uint8* pData)
{
	uint32 value;
	memcpy(&value, pData, sizeof(value));
	value = SwapUint32(value);
	memcpy(pData, &value, sizeof(value));
}

#endif // BYTE_ORDER_H
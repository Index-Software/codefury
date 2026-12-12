//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef HASH_H
#define HASH_H

#pragma once

#include "platform.h"

class CHash
{
public:
	static uint32 Mix(uint32 seed, uint32 index, uint32 stream)
	{
		uint32 h = seed;
		h ^= index + 0x9e3779b9u + (h << 6) + (h >> 2);
		h ^= stream + 0x9e3779b9u + (h << 6) + (h >> 2);
		h ^= h >> 16;
		h *= 0x7feb352du;
		h ^= h >> 15;
		h *= 0x846ca68bu;
		h ^= h >> 16;

		return h;
	}

	static float32 ToUnitFloat(uint32 h)
	{
		return float32(h >> 8) * (1.0f / 16777216.0f);
	}
};

#endif // HASH_H
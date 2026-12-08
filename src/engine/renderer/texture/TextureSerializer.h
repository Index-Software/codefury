//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TEXTURE_SERIALIZER_H
#define TEXTURE_SERIALIZER_H

#pragma once

#include "utils/UtlVector.h"

struct TextureData_t;

class CTextureSerializer
{
public:
	static bool Serialize(
		const TextureData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		TextureData_t& outData);
	static bool DeserializeHeader(
		const CUtlVector<uint8>& bytes,
		uint32 fileSize,
		TextureData_t& outData);
};

#endif // TEXTURE_SERIALIZER_H
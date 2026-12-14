//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TEXTURE_ENCODE_H
#define TEXTURE_ENCODE_H

#pragma once

#include "platform.h"
#include "renderer/texture/TextureData.h"
#include "renderer/TextureLayout.h"
#include "utils/UtlVector.h"

struct TextureLevel_t
{
	CUtlVector<float32> m_Channels;
	uint32 m_Width;
	uint32 m_Height;

	TextureLevel_t() :
		m_Width(0),
		m_Height(0)
	{
	}
};

class CTextureEncoder
{
public:
	static void BuildChain(
		const CUtlVector<uint8>& pixels,
		uint32 width,
		uint32 height,
		bool isSRGB,
		CUtlVector<TextureLevel_t>& outChain);
	static void EncodeChainLevel(
		const TextureLevel_t& level,
		bool isSRGB,
		CUtlVector<uint8>& outBytes);
	static void WriteArgbLevel(
		const CUtlVector<uint8>& pixels,
		uint8* pOut);
	static void WriteBlockLevel(
		const CUtlVector<uint8>& pixels,
		uint32 width,
		uint32 height,
		TextureFileFormat_t::Enum format,
		uint8* pOut);
	static bool BuildPayload(
		const CUtlVector<TextureLevel_t>& chain,
		const TextureDesc_t& desc,
		TextureFileFormat_t::Enum format,
		bool isSRGB,
		CUtlVector<uint8>& outPayload);
	static bool EncodeImage(
		const CUtlVector<uint8>& pixels,
		uint32 width,
		uint32 height,
		TextureFileFormat_t::Enum format,
		bool isSRGB,
		TextureFileWrapMode_t::Enum wrapMode,
		uint32 mipCount,
		TextureData_t& outData);
};

#endif // TEXTURE_ENCODE_H
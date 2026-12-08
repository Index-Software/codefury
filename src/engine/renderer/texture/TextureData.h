//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TEXTURE_DATA_H
#define TEXTURE_DATA_H

#pragma once

#include "platform.h"
#include "renderer/TextureLayout.h"
#include "utils/UtlVector.h"

static const uint16 s_TextureVersion = 1;
static const uint32 s_TexturePayloadOffset = 128;

struct TextureFileFormat_t
{
	enum Enum
	{
		ARGB8 = 1,
		BC1 = 2,
		BC3 = 3
	};
};

struct TextureFileKind_t
{
	enum Enum
	{
		Texture2D = 1,
		Cube = 2
	};
};

struct TextureFileFlags_t
{
	enum Enum
	{
		SRGB = 1
	};
};

struct TextureFileWrapMode_t
{
	enum Enum
	{
		Repeat = 1,
		MirroredRepeat = 2,
		ClampToEdge = 3
	};
};

struct TextureData_t
{
	CUtlVector<uint8> m_Payload;
	uint32 m_Width;
	uint32 m_Height;
	uint8 m_Format;
	uint8 m_Kind;
	uint8 m_MipCount;
	uint8 m_Flags;
	uint8 m_MaxLod;
	uint8 m_WrapMode;

	TextureData_t() :
		m_Width(0),
		m_Height(0),
		m_Format(TextureFileFormat_t::ARGB8),
		m_Kind(TextureFileKind_t::Texture2D),
		m_MipCount(1),
		m_Flags(0),
		m_MaxLod(0),
		m_WrapMode(TextureFileWrapMode_t::Repeat)
	{
	}

	TextureData_t(
		uint32 width,
		uint32 height,
		TextureFileFormat_t::Enum format,
		TextureFileKind_t::Enum kind,
		uint8 mipCount,
		uint8 flags,
		uint8 maxLod,
		TextureFileWrapMode_t::Enum wrapMode) :
		m_Width(width),
		m_Height(height),
		m_Format(uint8(format)),
		m_Kind(uint8(kind)),
		m_MipCount(mipCount),
		m_Flags(flags),
		m_MaxLod(maxLod),
		m_WrapMode(uint8(wrapMode))
	{
	}

	uint32 GetPayloadByteSize() const
	{
		TextureDesc_t desc;
		if (!GetDesc(desc))
		{
			return 0;
		}

		return CTextureLayout::GetTexturePayloadByteSize(desc);
	}

	bool GetDesc(TextureDesc_t& outDesc) const
	{
		switch (m_Format)
		{
			case TextureFileFormat_t::ARGB8:
				outDesc.m_Format = (m_Flags & TextureFileFlags_t::SRGB) != 0
					? TextureFormat_t::SARGB8
					: TextureFormat_t::ARGB8;
				break;
			case TextureFileFormat_t::BC1:
				outDesc.m_Format = (m_Flags & TextureFileFlags_t::SRGB) != 0
					? TextureFormat_t::SBC1
					: TextureFormat_t::BC1;
				break;
			case TextureFileFormat_t::BC3:
				outDesc.m_Format = (m_Flags & TextureFileFlags_t::SRGB) != 0
					? TextureFormat_t::SBC3
					: TextureFormat_t::BC3;
				break;
			default:
				return false;
		}

		switch (m_Kind)
		{
			case TextureFileKind_t::Texture2D:
				outDesc.m_Kind = TextureKind_t::Texture2D;
				break;
			case TextureFileKind_t::Cube:
				outDesc.m_Kind = TextureKind_t::Cube;
				break;
			default:
				return false;
		}

		outDesc.m_Width = m_Width;
		outDesc.m_Height = m_Height;
		outDesc.m_MipCount = m_MipCount;

		return true;
	}

	bool GetDesc(TextureDesc_t& outDesc, uint32 lod) const
	{
		if (lod > m_MaxLod || lod >= m_MipCount)
		{
			return false;
		}

		if (!GetDesc(outDesc))
		{
			return false;
		}

		const uint32 width = m_Width >> lod;
		const uint32 height = m_Height >> lod;

		outDesc.m_Width = width > 0 ? width : 1;
		outDesc.m_Height = height > 0 ? height : 1;
		outDesc.m_MipCount = m_MipCount - lod;

		return true;
	}
};

#endif // TEXTURE_DATA_H
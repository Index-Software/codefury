//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/texture/TextureSerializer.h"
#include "renderer/texture/TextureData.h"
#include "renderer/TextureLayout.h"
#include "mathsfury/Maths.h"
#include "utils/ByteStream.h"
#include "dbg.h"

static const uint32 s_FileMagic =
	uint32('T') |
	(uint32('E') << 8) |
	(uint32('X') << 16) |
	(uint32('R') << 24);
static const int32 s_FileHeaderSize = 32;
static const int32 s_PayloadOffset = int32(s_TexturePayloadOffset);

static bool IsValidFileFormat(uint8 format)
{
	return format == TextureFileFormat_t::ARGB8 ||
		format == TextureFileFormat_t::BC1 ||
		format == TextureFileFormat_t::BC3;
}

static bool IsCompressedFileFormat(uint8 format)
{
	return format == TextureFileFormat_t::BC1 ||
		format == TextureFileFormat_t::BC3;
}

static bool IsValidFileKind(uint8 kind)
{
	return kind == TextureFileKind_t::Texture2D ||
		kind == TextureFileKind_t::Cube;
}

static bool IsValidFileWrapMode(uint8 wrapMode)
{
	return wrapMode == TextureFileWrapMode_t::Repeat ||
		wrapMode == TextureFileWrapMode_t::MirroredRepeat ||
		wrapMode == TextureFileWrapMode_t::ClampToEdge;
}

static bool IsValidFileFlags(uint8 flags)
{
	return (flags & ~uint8(TextureFileFlags_t::SRGB)) == 0;
}

static bool IsValidDimensions(
	uint8 kind,
	uint8 format,
	uint8 mipCount,
	uint32 width,
	uint32 height)
{
	if (width == 0 || height == 0 ||
		width > CTextureLayout::s_MaxTextureSize ||
		height > CTextureLayout::s_MaxTextureSize)
	{
		return false;
	}
	if (mipCount == 0 ||
		mipCount > CTextureLayout::GetFullMipCount(width, height))
	{
		return false;
	}
	if (IsCompressedFileFormat(format) &&
		(!CMaths::IsPowerOfTwo(width) || !CMaths::IsPowerOfTwo(height)))
	{
		return false;
	}
	if (kind == TextureFileKind_t::Cube &&
		(width != height || (mipCount > 1 && !CMaths::IsPowerOfTwo(width))))
	{
		return false;
	}

	return true;
}

static bool IsValidTextureFields(const TextureData_t& data)
{
	if (!IsValidFileFormat(data.m_Format) ||
		!IsValidFileKind(data.m_Kind) ||
		!IsValidFileWrapMode(data.m_WrapMode) ||
		!IsValidFileFlags(data.m_Flags) ||
		data.m_MaxLod >= data.m_MipCount)
	{
		return false;
	}
	if (data.m_Kind == TextureFileKind_t::Cube &&
		data.m_WrapMode != TextureFileWrapMode_t::ClampToEdge)
	{
		return false;
	}
	if (!IsValidDimensions(
			data.m_Kind,
			data.m_Format,
			data.m_MipCount,
			data.m_Width,
			data.m_Height))
	{
		return false;
	}

	return true;
}

static bool IsValidTexture(const TextureData_t& data)
{
	TextureDesc_t desc;
	if (!IsValidTextureFields(data) || !data.GetDesc(desc))
	{
		return false;
	}

	return data.m_Payload.Count() ==
		int32(CTextureLayout::GetTexturePayloadByteSize(desc));
}

static bool ValidateHeaderData(const TextureData_t& data, uint32 dataSize)
{
	TextureDesc_t desc;
	if (!IsValidTextureFields(data) || !data.GetDesc(desc))
	{
		return false;
	}

	return dataSize == CTextureLayout::GetTexturePayloadByteSize(desc);
}

static bool ReadHeaderFields(
	const CUtlVector<uint8>& bytes,
	uint32 fileSize,
	TextureData_t& outData)
{
	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic;
	uint32 headerFileSize;
	uint32 dataSize;
	uint16 version;
	uint16 reserved0;
	uint16 width;
	uint16 height;
	uint16 reserved1;
	uint32 dataOffset;
	uint8 format;
	uint8 kind;
	uint8 mipCount;
	uint8 flags;
	uint8 maxLod;
	uint8 wrapMode;

	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint16(version) ||
		!reader.ReadUint16(reserved0) ||
		!reader.ReadUint32(headerFileSize) ||
		!reader.ReadBytes(&format, 1) ||
		!reader.ReadBytes(&kind, 1) ||
		!reader.ReadBytes(&mipCount, 1) ||
		!reader.ReadBytes(&flags, 1) ||
		!reader.ReadUint16(width) ||
		!reader.ReadUint16(height) ||
		!reader.ReadUint32(dataOffset) ||
		!reader.ReadUint32(dataSize) ||
		!reader.ReadBytes(&maxLod, 1) ||
		!reader.ReadBytes(&wrapMode, 1) ||
		!reader.ReadUint16(reserved1))
	{
		Error(
			"[CTextureSerializer] field \"header\": expected at "
			"least %d bytes, got %d\n",
			s_FileHeaderSize,
			bytes.Count());

		return false;
	}

	if (magic != s_FileMagic || version != s_TextureVersion)
	{
		Error(
			"[CTextureSerializer] field \"magic\": expected "
			"0x%08x, got 0x%08x; field \"version\": expected %u, "
			"got %u\n",
			s_FileMagic,
			magic,
			static_cast<unsigned int>(s_TextureVersion),
			static_cast<unsigned int>(version));

		return false;
	}

	outData.m_Format = format;
	outData.m_Kind = kind;
	outData.m_MipCount = mipCount;
	outData.m_Flags = flags;
	outData.m_Width = width;
	outData.m_Height = height;
	outData.m_MaxLod = maxLod;
	outData.m_WrapMode = wrapMode;

	return reserved0 == 0 && reserved1 == 0 &&
		dataOffset == uint32(s_PayloadOffset) &&
		headerFileSize == uint32(s_PayloadOffset) + dataSize &&
		headerFileSize == fileSize &&
		reader.m_Offset == s_FileHeaderSize &&
		ValidateHeaderData(outData, dataSize);
}

bool CTextureSerializer::Serialize(
	const TextureData_t& data,
	CUtlVector<uint8>& outBytes)
{
	if (!IsValidTexture(data))
	{
		return false;
	}

	TextureDesc_t desc;
	if (!data.GetDesc(desc))
	{
		return false;
	}

	const uint32 dataSize = CTextureLayout::GetTexturePayloadByteSize(desc);
	const uint32 fileSize = uint32(s_PayloadOffset) + dataSize;
	if (dataSize == 0 || fileSize > 0x7fffffff)
	{
		return false;
	}

	outBytes.SetCount(int32(fileSize));
	ByteWriter_t writer = { outBytes.Base(), 0 };
	writer.WriteZeros(int32(fileSize));
	writer.Seek(0);

	writer.WriteUint32(s_FileMagic);
	writer.WriteUint16(s_TextureVersion);
	writer.WriteUint16(0);
	writer.WriteUint32(fileSize);
	writer.WriteBytes(&data.m_Format, 1);
	writer.WriteBytes(&data.m_Kind, 1);
	writer.WriteBytes(&data.m_MipCount, 1);
	writer.WriteBytes(&data.m_Flags, 1);
	writer.WriteUint16(uint16(data.m_Width));
	writer.WriteUint16(uint16(data.m_Height));
	writer.WriteUint32(uint32(s_PayloadOffset));
	writer.WriteUint32(dataSize);
	writer.WriteBytes(&data.m_MaxLod, 1);
	writer.WriteBytes(&data.m_WrapMode, 1);
	writer.WriteUint16(0);

	writer.Seek(s_PayloadOffset);
	writer.WriteBytes(data.m_Payload.Base(), data.m_Payload.Count());

	return true;
}

bool CTextureSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	TextureData_t& outData)
{
	outData = TextureData_t();

	TextureDesc_t desc;
	if (bytes.Count() < s_PayloadOffset ||
		!ReadHeaderFields(bytes, uint32(bytes.Count()), outData) ||
		!outData.GetDesc(desc))
	{
		outData = TextureData_t();

		return false;
	}

	outData.m_Payload.SetCount(
		int32(CTextureLayout::GetTexturePayloadByteSize(desc)));
	ByteReader_t reader = { bytes.Base(), bytes.Count(), s_PayloadOffset };
	if (!reader.ReadBytes(outData.m_Payload.Base(), outData.m_Payload.Count()))
	{
		outData = TextureData_t();

		return false;
	}

	return true;
}

bool CTextureSerializer::DeserializeHeader(
	const CUtlVector<uint8>& bytes,
	uint32 fileSize,
	TextureData_t& outData)
{
	outData = TextureData_t();

	if (bytes.Count() != s_PayloadOffset)
	{
		return false;
	}

	if (!ReadHeaderFields(bytes, fileSize, outData))
	{
		const uint8 kind = outData.m_Kind;
		outData = TextureData_t();
		if (IsValidFileKind(kind))
		{
			outData.m_Kind = kind;
		}

		return false;
	}

	return true;
}
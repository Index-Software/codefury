//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "TextureGenerator.h"
#include "mathsfury/Maths.h"
#include "renderer/TextureLayout.h"
#include "renderer/ibl/EnvironmentFaces.h"
#include "renderer/texture/ColorSpace.h"
#include "renderer/texture/TextureData.h"
#include "renderer/texture/TextureSerializer.h"
#include "tools/common/FileIO.h"
#include "utils/ByteStream.h"
#include "utils/FixedString.h"
#include <ctype.h>
#include <filesystem>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#define RGBCX_USE_SMALLER_TABLES 1
#define RGBCX_IMPLEMENTATION
#include "rgbcx/rgbcx.h"

static const uint32 s_EncodeLevel = 10;
static const int32 s_DdsHeaderSize = 128;
static const uint32 s_DdsMagic = 0x20534444;
static const uint32 s_DdsSize = 124;
static const uint32 s_DdsRequiredFlags =
	0x1 | 0x2 | 0x4 | 0x1000;
static const uint32 s_DdsTextureCap = 0x1000;
static const uint32 s_DdsComplexCap = 0x8;
static const uint32 s_DdsMipmapCap = 0x400000;
static const uint32 s_DdsCubeCap = 0x200;
static const uint32 s_DdsCubeFaceCaps =
	0x400 | 0x800 | 0x1000 | 0x2000 | 0x4000 | 0x8000;
static const uint32 s_DdsVolumeCap = 0x200000;
static const uint32 s_Dxt1FourCC = 0x31545844;
static const uint32 s_Dxt5FourCC = 0x35545844;
static const uint32 s_Dx10FourCC = 0x30315844;
static const float32 s_MaxAlphaCoverageScale = 16.0f;
static const uint32 s_AlphaCoverageIterations = 20;

struct GenerateContext_t
{
	TextureData_t m_Texture;
	CFixedString m_Error;
};

struct DdsInfo_t
{
	uint32 m_Width;
	uint32 m_Height;
	uint32 m_MipCount;
	uint32 m_FaceCount;
	TextureFileFormat_t::Enum m_Format;
};

struct Level_t
{
	CUtlVector<float32> m_Channels;
	uint32 m_Width;
	uint32 m_Height;

	Level_t() :
		m_Width(0),
		m_Height(0)
	{
	}
};

static bool Fail(GenerateContext_t& context, const char* pReason)
{
	context.m_Error = pReason;

	return false;
}

static bool ReturnError(
	GenerateContext_t& context,
	TextureData_t& outData,
	CFixedString& outError)
{
	outData = TextureData_t();
	outError = context.m_Error;

	return false;
}

static uint32 NextLevelSize(uint32 size)
{
	return CTextureLayout::GetMipLevelSize(size, 1);
}

static float32 DecodeChannel(uint8 value, bool isSRGB)
{
	const float32 normalized = float32(value) / 255.0f;

	return isSRGB ? CColorSpace::SRGBToLinear(normalized) : normalized;
}

static void BuildChain(
	const CUtlVector<uint8>& pixels,
	uint32 width,
	uint32 height,
	bool isSRGB,
	CUtlVector<Level_t>& outChain)
{
	Level_t base;
	base.m_Width = width;
	base.m_Height = height;
	base.m_Channels.SetCount(int32(width * height * 4));
	for (uint32 i = 0; i < width * height; i++)
	{
		for (uint32 channel = 0; channel < 3; channel++)
		{
			base.m_Channels[int32(i * 4 + channel)] = DecodeChannel(
				pixels[int32(i * 4 + channel)],
				isSRGB);
		}
		base.m_Channels[int32(i * 4 + 3)] =
			float32(pixels[int32(i * 4 + 3)]) / 255.0f;
	}

	outChain.AddToTail(base);
	while (outChain.Tail().m_Width > 1 || outChain.Tail().m_Height > 1)
	{
		const Level_t& source = outChain.Tail();
		Level_t next;
		next.m_Width = NextLevelSize(source.m_Width);
		next.m_Height = NextLevelSize(source.m_Height);
		next.m_Channels.SetCount(
			int32(next.m_Width * next.m_Height * 4));
		for (uint32 y = 0; y < next.m_Height; y++)
		{
			for (uint32 x = 0; x < next.m_Width; x++)
			{
				for (uint32 channel = 0; channel < 4; channel++)
				{
					float32 sum = 0.0f;
					uint32 count = 0;
					for (uint32 dy = 0; dy < 2; dy++)
					{
						const uint32 sy = y * 2 + dy;
						if (sy >= source.m_Height)
						{
							continue;
						}
						for (uint32 dx = 0; dx < 2; dx++)
						{
							const uint32 sx = x * 2 + dx;
							if (sx >= source.m_Width)
							{
								continue;
							}
							sum += source.m_Channels[
								int32((sy * source.m_Width + sx) * 4 +
									channel)];
							count++;
						}
					}
					next.m_Channels[int32(
						(y * next.m_Width + x) * 4 + channel)] =
						sum / float32(count);
				}
			}
		}
		outChain.AddToTail(next);
	}
}

static float32 ScaledAlphaCoverage(
	const Level_t& level,
	float32 cutoff,
	float32 scale)
{
	uint32 coveredCount = 0;
	const uint32 texelCount = level.m_Width * level.m_Height;
	for (uint32 i = 0; i < texelCount; i++)
	{
		float32 alpha = level.m_Channels[int32(i * 4 + 3)] * scale;
		if (alpha > 1.0f)
		{
			alpha = 1.0f;
		}
		if (alpha >= cutoff)
		{
			coveredCount++;
		}
	}


	return texelCount != 0
		? float32(coveredCount) / float32(texelCount)
		: 0.0f;
}

static void ApplyAlphaCoverage(
	CUtlVector<Level_t>& chain,
	float32 cutoff)
{
	if (chain.Count() <= 1)
	{
		return;
	}

	const float32 referenceCoverage = ScaledAlphaCoverage(
		chain[0],
		cutoff,
		1.0f);
	for (int32 levelIndex = 1; levelIndex < chain.Count(); levelIndex++)
	{
		Level_t& level = chain[levelIndex];
		float32 lowScale = 0.0f;
		float32 highScale = s_MaxAlphaCoverageScale;
		for (uint32 iteration = 0;
			iteration < s_AlphaCoverageIterations;
			iteration++)
		{
			const float32 scale = (lowScale + highScale) * 0.5f;
			const float32 coverage = ScaledAlphaCoverage(
				level,
				cutoff,
				scale);
			if (coverage < referenceCoverage)
			{
				lowScale = scale;
			}
			else
			{
				highScale = scale;
			}
		}
		const float32 lowCoverage = ScaledAlphaCoverage(
			level,
			cutoff,
			lowScale);
		const float32 highCoverage = ScaledAlphaCoverage(
			level,
			cutoff,
			highScale);
		float32 lowDistance = lowCoverage - referenceCoverage;
		if (lowDistance < 0.0f)
		{
			lowDistance = -lowDistance;
		}
		float32 highDistance = highCoverage - referenceCoverage;
		if (highDistance < 0.0f)
		{
			highDistance = -highDistance;
		}
		const float32 scale = highDistance < lowDistance
			? highScale
			: lowScale;
		const uint32 texelCount = level.m_Width * level.m_Height;
		for (uint32 i = 0; i < texelCount; i++)
		{
			float32& alpha = level.m_Channels[int32(i * 4 + 3)];
			alpha *= scale;
			if (alpha > 1.0f)
			{
				alpha = 1.0f;
			}
		}
	}
}

static void EncodeChainLevel(
	const Level_t& level,
	bool isSRGB,
	CUtlVector<uint8>& outBytes)
{
	outBytes.SetCount(int32(level.m_Width * level.m_Height * 4));
	for (uint32 i = 0; i < level.m_Width * level.m_Height; i++)
	{
		for (uint32 channel = 0; channel < 3; channel++)
		{
			const float32 linear = level.m_Channels[int32(i * 4 + channel)];
			const float32 value = isSRGB
				? CColorSpace::LinearToSRGB(linear)
				: linear;
			outBytes[int32(i * 4 + channel)] =
				uint8(value * 255.0f + 0.5f);
		}
		outBytes[int32(i * 4 + 3)] = uint8(
			level.m_Channels[int32(i * 4 + 3)] * 255.0f + 0.5f);
	}
}

static void InitEncoder()
{
	static bool s_IsInitialized = false;
	if (!s_IsInitialized)
	{
		rgbcx::init(rgbcx::bc1_approx_mode::cBC1Ideal);
		s_IsInitialized = true;
	}
}

static void WriteArgbLevel(const CUtlVector<uint8>& pixels, uint8* pOut)
{
	for (int32 i = 0; i < pixels.Count(); i += 4)
	{
		pOut[i + 0] = pixels[i + 3];
		pOut[i + 1] = pixels[i + 0];
		pOut[i + 2] = pixels[i + 1];
		pOut[i + 3] = pixels[i + 2];
	}
}

static void WriteBlockLevel(
	const CUtlVector<uint8>& pixels,
	uint32 width,
	uint32 height,
	TextureFileFormat_t::Enum format,
	uint8* pOut)
{
	InitEncoder();

	CUtlVector<uint8> block;
	block.SetCount(64);
	const uint32 blockWidth = (width + 3) / 4;
	const uint32 blockHeight = (height + 3) / 4;
	const uint32 blockSize = format == TextureFileFormat_t::BC1 ? 8 : 16;
	for (uint32 blockY = 0; blockY < blockHeight; blockY++)
	{
		for (uint32 blockX = 0; blockX < blockWidth; blockX++)
		{
			for (uint32 pixelY = 0; pixelY < 4; pixelY++)
			{
				const uint32 sourceY = blockY * 4 + pixelY < height
					? blockY * 4 + pixelY
					: height - 1;
				for (uint32 pixelX = 0; pixelX < 4; pixelX++)
				{
					const uint32 sourceX = blockX * 4 + pixelX < width
						? blockX * 4 + pixelX
						: width - 1;
					for (uint32 channel = 0; channel < 4; channel++)
					{
						block[int32((pixelY * 4 + pixelX) * 4 + channel)] =
							pixels[int32(
								(sourceY * width + sourceX) * 4 + channel)];
					}
				}
			}
			if (format == TextureFileFormat_t::BC1)
			{
				rgbcx::encode_bc1(
					s_EncodeLevel,
					pOut,
					block.Base(),
					true,
					false);
			}
			else
			{
				rgbcx::encode_bc3(s_EncodeLevel, pOut, block.Base());
			}
			pOut += blockSize;
		}
	}
}

static bool BuildImagePayload(
	const CUtlVector<Level_t>& chain,
	const TextureDesc_t& desc,
	TextureFileFormat_t::Enum format,
	bool isSRGB,
	GenerateContext_t& context)
{
	const uint32 payloadSize =
		CTextureLayout::GetTexturePayloadByteSize(desc);
	context.m_Texture.m_Payload.SetCount(int32(payloadSize));
	memset(
		context.m_Texture.m_Payload.Base(),
		0,
		size_t(payloadSize));

	CUtlVector<uint8> levelBytes;
	uint32 offset = 0;
	for (uint32 level = 0; level < desc.m_MipCount; level++)
	{
		const uint32 levelWidth = CTextureLayout::GetMipLevelSize(
			desc.m_Width,
			level);
		const uint32 levelHeight = CTextureLayout::GetMipLevelSize(
			desc.m_Height,
			level);
		EncodeChainLevel(chain[int32(level)], isSRGB, levelBytes);
		uint8* pOut = context.m_Texture.m_Payload.Base() + int32(offset);
		if (format == TextureFileFormat_t::ARGB8)
		{
			WriteArgbLevel(levelBytes, pOut);
		}
		else
		{
			WriteBlockLevel(
				levelBytes,
				levelWidth,
				levelHeight,
				format,
				pOut);
		}
		offset += CTextureLayout::GetTextureLevelByteSize(
			desc.m_Format,
			desc.m_Width,
			desc.m_Height,
			level);
	}

	return true;
}

static bool ResolveImageFormat(
	const CUtlVector<uint8>& pixels,
	uint32 width,
	uint32 height,
	const TextureOptions_t& options,
	TextureFileFormat_t::Enum& outFormat,
	GenerateContext_t& context)
{
	if (options.m_Format == 0)
	{
		if (!CMaths::IsPowerOfTwo(width) || !CMaths::IsPowerOfTwo(height))
		{
			outFormat = TextureFileFormat_t::ARGB8;

			return true;
		}

		bool hasAlpha = false;
		for (int32 i = 3; i < pixels.Count(); i += 4)
		{
			hasAlpha = hasAlpha || pixels[i] < 255;
		}

		outFormat = hasAlpha
			? TextureFileFormat_t::BC3
			: TextureFileFormat_t::BC1;

		return true;
	}

	if (options.m_Format != TextureFileFormat_t::ARGB8 &&
		(!CMaths::IsPowerOfTwo(width) || !CMaths::IsPowerOfTwo(height)))
	{
		return Fail(
			context,
			"compressed formats need power-of-two dimensions, "
			"use --format=argb8");
	}

	outFormat = TextureFileFormat_t::Enum(options.m_Format);

	return true;
}

static bool BuildImageTexture(
	const char* pPath,
	const TextureOptions_t& options,
	GenerateContext_t& context)
{
	int32 width = 0;
	int32 height = 0;
	int32 channels = 0;
	uint8* pPixels = stbi_load(pPath, &width, &height, &channels, 4);
	if (!pPixels)
	{
		return Fail(context, "failed to decode image");
	}
	if (width <= 0 || height <= 0 ||
		width > int32(CTextureLayout::s_MaxTextureSize) ||
		height > int32(CTextureLayout::s_MaxTextureSize))
	{
		stbi_image_free(pPixels);

		return Fail(context, "image dimensions are out of range");
	}

	CUtlVector<uint8> pixels;
	pixels.SetCount(width * height * 4);
	memcpy(pixels.Base(), pPixels, size_t(pixels.Count()));
	stbi_image_free(pPixels);

	TextureFileFormat_t::Enum format;
	if (!ResolveImageFormat(
			pixels,
			uint32(width),
			uint32(height),
			options,
			format,
			context))
	{
		return false;
	}

	if (options.m_AlphaCoverage != 0.0f)
	{
		if (!options.m_IsMipsFull)
		{
			return Fail(context, "alpha coverage needs full mips");
		}
		if (format != TextureFileFormat_t::ARGB8 &&
			format != TextureFileFormat_t::BC3)
		{
			return Fail(
				context,
				"alpha coverage needs argb8 or bc3");
		}
	}

	const uint32 mipCount = options.m_IsMipsFull
		? CTextureLayout::GetFullMipCount(uint32(width), uint32(height))
		: 1;
	if (options.m_MaxLod >= mipCount)
	{
		return Fail(context, "max lod must be smaller than the mip count");
	}

	TextureFileWrapMode_t::Enum wrapMode =
		options.m_WrapMode != 0
			? TextureFileWrapMode_t::Enum(options.m_WrapMode)
			: TextureFileWrapMode_t::Repeat;

	context.m_Texture = TextureData_t(
		uint32(width),
		uint32(height),
		format,
		TextureFileKind_t::Texture2D,
		uint8(mipCount),
		options.m_IsSRGB ? uint8(TextureFileFlags_t::SRGB) : 0,
		uint8(options.m_MaxLod),
		wrapMode);

	TextureDesc_t desc;
	context.m_Texture.GetDesc(desc);

	CUtlVector<Level_t> chain;
	BuildChain(pixels, uint32(width), uint32(height), options.m_IsSRGB, chain);
	if (options.m_AlphaCoverage != 0.0f)
	{
		ApplyAlphaCoverage(chain, options.m_AlphaCoverage);
	}

	return BuildImagePayload(chain, desc, format, options.m_IsSRGB, context);
}

static bool BuildEquirectTexture(
	const char* pPath,
	const TextureOptions_t& options,
	GenerateContext_t& context)
{
	if (options.m_AlphaCoverage != 0.0f)
	{
		return Fail(
			context,
			"alpha coverage is not supported for equirect textures");
	}

	int32 width = 0;
	int32 height = 0;
	int32 channels = 0;
	uint8* pPixels = stbi_load(pPath, &width, &height, &channels, 4);
	if (!pPixels)
	{
		return Fail(context, "failed to decode image");
	}
	if (width <= 0 || height <= 0 ||
		width > int32(CTextureLayout::s_MaxTextureSize) ||
		height > int32(CTextureLayout::s_MaxTextureSize))
	{
		stbi_image_free(pPixels);

		return Fail(context, "image dimensions are out of range");
	}

	CUtlVector<uint8> pixels;
	pixels.SetCount(width * height * 4);
	memcpy(pixels.Base(), pPixels, size_t(pixels.Count()));
	stbi_image_free(pPixels);

	const uint32 faceSize = options.m_EquirectFaceSize;
	if (faceSize == 0 || !CMaths::IsPowerOfTwo(faceSize))
	{
		return Fail(
			context,
			"equirect face size must be a power of two");
	}
	if (faceSize > CTextureLayout::s_MaxTextureSize)
	{
		return Fail(context, "equirect face size is out of range");
	}
	if (options.m_WrapMode != 0 &&
		options.m_WrapMode != TextureFileWrapMode_t::ClampToEdge)
	{
		return Fail(context, "cube textures always use clamp wrap");
	}

	const TextureFileFormat_t::Enum format =
		options.m_Format != 0
			? TextureFileFormat_t::Enum(options.m_Format)
			: TextureFileFormat_t::BC1;
	const uint32 mipCount = options.m_IsMipsFull
		? CTextureLayout::GetFullMipCount(faceSize, faceSize)
		: 1;
	if (options.m_MaxLod >= mipCount)
	{
		return Fail(context, "max lod must be smaller than the mip count");
	}

	context.m_Texture = TextureData_t(
		faceSize,
		faceSize,
		format,
		TextureFileKind_t::Cube,
		uint8(mipCount),
		options.m_IsSRGB ? uint8(TextureFileFlags_t::SRGB) : 0,
		uint8(options.m_MaxLod),
		TextureFileWrapMode_t::ClampToEdge);

	TextureDesc_t desc;
	context.m_Texture.GetDesc(desc);

	CUtlVector< CUtlVector<uint8> > faces;
	CEnvironmentFaces::ConvertEquirectToFaces(
		pixels.Base(),
		width,
		height,
		int32(faceSize),
		faces);
	for (uint32 face = 0; face < 6; face++)
	{
		for (int32 i = 3; i < faces[int32(face)].Count(); i += 4)
		{
			faces[int32(face)][i] = 255;
		}
	}

	const uint32 payloadSize =
		CTextureLayout::GetTexturePayloadByteSize(desc);
	context.m_Texture.m_Payload.SetCount(int32(payloadSize));
	memset(context.m_Texture.m_Payload.Base(), 0, size_t(payloadSize));

	const uint32 faceStride = CTextureLayout::GetTextureFaceStride(desc);
	CUtlVector<uint8> levelBytes;
	for (uint32 face = 0; face < 6; face++)
	{
		CUtlVector<Level_t> chain;
		BuildChain(
			faces[int32(face)],
			faceSize,
			faceSize,
			options.m_IsSRGB,
			chain);
		uint32 levelOffset = 0;
		for (uint32 level = 0; level < mipCount; level++)
		{
			const uint32 levelWidth = CTextureLayout::GetMipLevelSize(
				faceSize,
				level);
			const uint32 levelHeight = CTextureLayout::GetMipLevelSize(
				faceSize,
				level);
			EncodeChainLevel(chain[int32(level)], options.m_IsSRGB, levelBytes);
			uint8* pOut = context.m_Texture.m_Payload.Base() +
				int32(face * faceStride + levelOffset);
			if (format == TextureFileFormat_t::ARGB8)
			{
				WriteArgbLevel(levelBytes, pOut);
			}
			else
			{
				WriteBlockLevel(
					levelBytes,
					levelWidth,
					levelHeight,
					format,
					pOut);
			}
			levelOffset += CTextureLayout::GetTextureLevelByteSize(
				desc.m_Format,
				desc.m_Width,
				desc.m_Height,
				level);
		}
	}

	return true;
}

static uint32 GetDdsPayloadSize(
	TextureFileFormat_t::Enum format,
	uint32 width,
	uint32 height,
	uint32 mipCount,
	uint32 faceCount)
{
	const TextureFormat_t::Enum layoutFormat =
		format == TextureFileFormat_t::BC1
			? TextureFormat_t::BC1
			: TextureFormat_t::BC3;
	uint32 faceSize = 0;
	for (uint32 level = 0; level < mipCount; level++)
	{
		faceSize += CTextureLayout::GetTextureLevelByteSize(
			layoutFormat,
			width,
			height,
			level);
	}

	return faceCount * faceSize;
}

static bool ParseDds(
	const CUtlVector<uint8>& bytes,
	DdsInfo_t& outInfo,
	GenerateContext_t& context)
{
	if (bytes.Count() < s_DdsHeaderSize)
	{
		return Fail(context, "file is too small for a DDS header");
	}

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic;
	uint32 size;
	uint32 flags;
	uint32 height;
	uint32 width;
	uint32 pitch;
	uint32 depth;
	uint32 mipMapCount;
	if (!reader.ReadUint32(magic) || !reader.ReadUint32(size) ||
		!reader.ReadUint32(flags) || !reader.ReadUint32(height) ||
		!reader.ReadUint32(width) || !reader.ReadUint32(pitch) ||
		!reader.ReadUint32(depth) || !reader.ReadUint32(mipMapCount))
	{
		return Fail(context, "DDS header is truncated");
	}

	uint32 reserved;
	for (uint32 i = 0; i < 11; i++)
	{
		if (!reader.ReadUint32(reserved))
		{
			return Fail(context, "DDS header is truncated");
		}
	}

	uint32 pixelFormatSize;
	uint32 pixelFormatFlags;
	uint32 fourCC;
	uint32 bitCount;
	uint32 masks[4];
	if (!reader.ReadUint32(pixelFormatSize) ||
		!reader.ReadUint32(pixelFormatFlags) ||
		!reader.ReadUint32(fourCC) || !reader.ReadUint32(bitCount) ||
		!reader.ReadUint32(masks[0]) || !reader.ReadUint32(masks[1]) ||
		!reader.ReadUint32(masks[2]) || !reader.ReadUint32(masks[3]))
	{
		return Fail(context, "DDS header is truncated");
	}

	uint32 caps;
	uint32 caps2;
	uint32 caps3;
	uint32 caps4;
	uint32 reserved2;
	if (!reader.ReadUint32(caps) || !reader.ReadUint32(caps2) ||
		!reader.ReadUint32(caps3) || !reader.ReadUint32(caps4) ||
		!reader.ReadUint32(reserved2))
	{
		return Fail(context, "DDS header is truncated");
	}

	if (magic != s_DdsMagic)
	{
		return Fail(context, "unsupported DDS header layout");
	}
	if (size != s_DdsSize ||
		(flags & s_DdsRequiredFlags) != s_DdsRequiredFlags)
	{
		return Fail(context, "unsupported DDS header layout");
	}
	if (fourCC == s_Dx10FourCC)
	{
		return Fail(context, "DDS DX10 header is not supported");
	}
	if (fourCC != s_Dxt1FourCC && fourCC != s_Dxt5FourCC)
	{
		return Fail(context, "unsupported DDS pixel format");
	}
	if (caps2 & s_DdsVolumeCap)
	{
		return Fail(context, "DDS volume textures are not supported");
	}
	if ((caps & s_DdsTextureCap) == 0)
	{
		return Fail(context, "DDS caps are missing the texture flag");
	}

	if (width == 0 || height == 0 ||
		width > CTextureLayout::s_MaxTextureSize ||
		height > CTextureLayout::s_MaxTextureSize)
	{
		return Fail(context, "DDS dimensions are out of range");
	}
	if (!CMaths::IsPowerOfTwo(width) || !CMaths::IsPowerOfTwo(height))
	{
		return Fail(
			context,
			"DDS dimensions must be power of two for compressed data");
	}

	outInfo.m_Width = width;
	outInfo.m_Height = height;
	outInfo.m_Format = fourCC == s_Dxt1FourCC
		? TextureFileFormat_t::BC1
		: TextureFileFormat_t::BC3;
	outInfo.m_MipCount = mipMapCount > 0 ? mipMapCount : 1;
	if (outInfo.m_MipCount >
		CTextureLayout::GetFullMipCount(width, height))
	{
		return Fail(context, "DDS mip count is out of range");
	}
	if (outInfo.m_MipCount > 1 &&
		(caps & (s_DdsComplexCap | s_DdsMipmapCap)) !=
			(s_DdsComplexCap | s_DdsMipmapCap))
	{
		return Fail(context, "DDS caps are missing the mipmap flags");
	}
	if (caps2 & s_DdsCubeCap)
	{
		if ((caps2 & s_DdsCubeFaceCaps) != s_DdsCubeFaceCaps)
		{
			return Fail(context, "DDS cube map is missing faces");
		}
		outInfo.m_FaceCount = 6;
	}
	else
	{
		outInfo.m_FaceCount = 1;
	}

	if (bytes.Count() != s_DdsHeaderSize + GetDdsPayloadSize(
			outInfo.m_Format,
			width,
			height,
			outInfo.m_MipCount,
			outInfo.m_FaceCount))
	{
		return Fail(context, "DDS payload size does not match the header");
	}

	return true;
}

static bool BuildDdsPayload(
	const CUtlVector<uint8>& bytes,
	const DdsInfo_t& info,
	const TextureDesc_t& desc,
	GenerateContext_t& context)
{
	context.m_Texture.m_Payload.SetCount(
		int32(CTextureLayout::GetTexturePayloadByteSize(desc)));
	memset(
		context.m_Texture.m_Payload.Base(),
		0,
		size_t(context.m_Texture.m_Payload.Count()));

	const uint32 faceStride = CTextureLayout::GetTextureFaceStride(desc);
	uint32 sourceOffset = uint32(s_DdsHeaderSize);
	for (uint32 face = 0; face < info.m_FaceCount; face++)
	{
		uint32 levelOffset = 0;
		for (uint32 level = 0; level < info.m_MipCount; level++)
		{
			const uint32 levelSize = CTextureLayout::GetTextureLevelByteSize(
				desc.m_Format,
				desc.m_Width,
				desc.m_Height,
				level);
			if (level < desc.m_MipCount)
			{
				memcpy(
					context.m_Texture.m_Payload.Base() +
						int32(face * faceStride + levelOffset),
					bytes.Base() + int32(sourceOffset),
					size_t(levelSize));
				levelOffset += levelSize;
			}
			sourceOffset += levelSize;
		}
	}

	return true;
}

static bool BuildDdsTexture(
	const char* pPath,
	const TextureOptions_t& options,
	GenerateContext_t& context)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return Fail(context, "failed to read file");
	}

	DdsInfo_t info;
	if (!ParseDds(bytes, info, context))
	{
		return false;
	}

	if (options.m_Format != 0 &&
		options.m_Format != int(info.m_Format))
	{
		const char* pSourceName = info.m_Format == TextureFileFormat_t::BC1
			? "DXT1"
			: "DXT5";
		const char* pFormatName = info.m_Format == TextureFileFormat_t::BC1
			? "bc1"
			: "bc3";
		char buffer[128];
		snprintf(
			buffer,
			sizeof(buffer),
			"DDS data is %s, pass --format=%s or omit the format",
			pSourceName,
			pFormatName);
		context.m_Error = buffer;

		return false;
	}

	const bool isCube = info.m_FaceCount == 6;
	if (isCube && options.m_WrapMode != 0 &&
		options.m_WrapMode != TextureFileWrapMode_t::ClampToEdge)
	{
		return Fail(context, "cube textures always use clamp wrap");
	}

	const uint32 mipCount = options.m_IsMipsFull
		? info.m_MipCount
		: 1;
	if (options.m_MaxLod >= mipCount)
	{
		return Fail(context, "max lod must be smaller than the mip count");
	}

	TextureFileWrapMode_t::Enum wrapMode = isCube
		? TextureFileWrapMode_t::ClampToEdge
		: (options.m_WrapMode != 0
			? TextureFileWrapMode_t::Enum(options.m_WrapMode)
			: TextureFileWrapMode_t::Repeat);

	context.m_Texture = TextureData_t(
		info.m_Width,
		info.m_Height,
		info.m_Format,
		isCube ? TextureFileKind_t::Cube : TextureFileKind_t::Texture2D,
		uint8(mipCount),
		options.m_IsSRGB ? uint8(TextureFileFlags_t::SRGB) : 0,
		uint8(options.m_MaxLod),
		wrapMode);

	TextureDesc_t desc;
	context.m_Texture.GetDesc(desc);

	return BuildDdsPayload(bytes, info, desc, context);
}

static std::string GetExtension(const char* pPath)
{
	std::filesystem::path inputPath(pPath);
	std::string extension = inputPath.extension().string();
	for (size_t i = 0; i < extension.length(); i++)
	{
		extension[i] = char(tolower(extension[i]));
	}

	return extension;
}

static bool HasImageExtension(const char* pPath)
{
	const std::string extension = GetExtension(pPath);

	return extension == ".png" || extension == ".jpg" ||
		extension == ".jpeg";
}

static bool HasDdsExtension(const char* pPath)
{
	return GetExtension(pPath) == ".dds";
}

bool CTextureGenerator::Generate(
	const char* pPath,
	const TextureOptions_t& options,
	TextureData_t& outData,
	CFixedString& outError)
{
	GenerateContext_t context;
	if (!pPath || !pPath[0])
	{
		outError = "missing input path";

		return false;
	}

	if (HasDdsExtension(pPath))
	{
		if (options.m_EquirectFaceSize != 0)
		{
			context.m_Error =
				"equirect option is not supported for DDS input";

			return ReturnError(context, outData, outError);
		}
		if (options.m_AlphaCoverage != 0.0f)
		{
			context.m_Error =
				"alpha coverage is not supported for DDS input";

			return ReturnError(context, outData, outError);
		}
		if (!BuildDdsTexture(pPath, options, context))
		{
			return ReturnError(context, outData, outError);
		}
	}
	else if (HasImageExtension(pPath))
	{
		const bool built = options.m_EquirectFaceSize != 0
			? BuildEquirectTexture(pPath, options, context)
			: BuildImageTexture(pPath, options, context);
		if (!built)
		{
			return ReturnError(context, outData, outError);
		}
	}
	else
	{
		context.m_Error =
			"unsupported input format, use png, jpg, jpeg or dds";

		return ReturnError(context, outData, outError);
	}

	outData = context.m_Texture;

	return true;
}

static const char* GetFormatName(uint8 format)
{
	if (format == TextureFileFormat_t::ARGB8)
	{
		return "ARGB8";
	}

	return format == TextureFileFormat_t::BC1 ? "BC1" : "BC3";
}

static const char* GetKindName(uint8 kind)
{
	return kind == TextureFileKind_t::Cube ? "cube" : "2D";
}

static const char* GetWrapName(uint8 wrapMode)
{
	if (wrapMode == TextureFileWrapMode_t::Repeat)
	{
		return "repeat";
	}

	return wrapMode == TextureFileWrapMode_t::MirroredRepeat
		? "mirror"
		: "clamp";
}

static int DumpTexture(const char* pPath)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return Fail(pPath, "failed to read file");
	}
	if (bytes.Count() < 4 || memcmp(bytes.Base(), "TEXR", 4) != 0)
	{
		return Fail(pPath, "unsupported asset format");
	}

	TextureData_t texture;
	if (!CTextureSerializer::Deserialize(bytes, texture))
	{
		return Fail(pPath, "invalid texture");
	}

	TextureDesc_t desc;
	texture.GetDesc(desc);

	printf("TEXR version %u\n", unsigned(s_TextureVersion));
	printf(
		"format %s, srgb %s, kind %s, wrap %s\n",
		GetFormatName(texture.m_Format),
		(texture.m_Flags & TextureFileFlags_t::SRGB) != 0 ? "on" : "off",
		GetKindName(texture.m_Kind),
		GetWrapName(texture.m_WrapMode));
	printf(
		"width %u, height %u, mip count %u, max lod %u\n",
		unsigned(texture.m_Width),
		unsigned(texture.m_Height),
		unsigned(texture.m_MipCount),
		unsigned(texture.m_MaxLod));
	printf(
		"file size %u, data offset %u, data size %u\n",
		unsigned(bytes.Count()),
		unsigned(s_TexturePayloadOffset),
		unsigned(texture.m_Payload.Count()));

	for (uint32 level = 0; level < texture.m_MipCount; level++)
	{
		printf(
			"level %u: %u bytes\n",
			unsigned(level),
			unsigned(CTextureLayout::GetTextureLevelByteSize(
				desc.m_Format,
				texture.m_Width,
				texture.m_Height,
				level)));
	}

	return 0;
}

static bool ParseUInt32(const char* pText, uint32& outValue)
{
	if (!pText || !pText[0])
	{
		return false;
	}

	uint32 value = 0;
	for (const char* p = pText; *p; p++)
	{
		if (*p < '0' || *p > '9')
		{
			return false;
		}
		if (value > (0xffffffffu - uint32(*p - '0')) / 10)
		{
			return false;
		}
		value = value * 10 + uint32(*p - '0');
	}

	outValue = value;

	return true;
}

static bool ParseAlphaCoverage(const char* pText, float32& outValue)
{
	if (!pText || !pText[0])
	{
		return false;
	}
	for (const char* p = pText; *p; p++)
	{
		if (!isdigit((unsigned char)*p) && *p != '.' && *p != 'e' &&
			*p != 'E' && *p != '+' && *p != '-')
		{
			return false;
		}
	}

	char* pEnd = CF_NULL;
	const float32 value = strtof(pText, &pEnd);
	if (pEnd == pText || *pEnd != 0 || value <= 0.0f || value >= 1.0f)
	{
		return false;
	}

	outValue = value;

	return outValue > 0.0f && outValue < 1.0f;
}

static bool ApplyOption(
	const char* pArgument,
	TextureOptions_t& options,
	CFixedString& outError)
{
	char buffer[128];
	const char* pEquals = strchr(pArgument, '=');
	if (!pEquals)
	{
		snprintf(buffer, sizeof(buffer), "unknown option '%s'", pArgument);
		outError = buffer;

		return false;
	}

	const size_t nameLength = size_t(pEquals - pArgument);
	char name[32];
	if (nameLength == 0 || nameLength >= sizeof(name))
	{
		snprintf(buffer, sizeof(buffer), "unknown option '%s'", pArgument);
		outError = buffer;

		return false;
	}
	memcpy(name, pArgument, nameLength);
	name[nameLength] = 0;
	const char* pValue = pEquals + 1;

	if (strcmp(name, "--format") == 0)
	{
		if (strcmp(pValue, "auto") == 0)
		{
			options.m_Format = 0;

			return true;
		}
		if (strcmp(pValue, "argb8") == 0)
		{
			options.m_Format = TextureFileFormat_t::ARGB8;

			return true;
		}
		if (strcmp(pValue, "bc1") == 0)
		{
			options.m_Format = TextureFileFormat_t::BC1;

			return true;
		}
		if (strcmp(pValue, "bc3") == 0)
		{
			options.m_Format = TextureFileFormat_t::BC3;

			return true;
		}
		snprintf(buffer, sizeof(buffer), "unknown format '%s'", pValue);
	}
	else if (strcmp(name, "--srgb") == 0)
	{
		if (strcmp(pValue, "on") == 0)
		{
			options.m_IsSRGB = true;

			return true;
		}
		if (strcmp(pValue, "off") == 0)
		{
			options.m_IsSRGB = false;

			return true;
		}
		snprintf(buffer, sizeof(buffer), "srgb must be on or off");
	}
	else if (strcmp(name, "--mips") == 0)
	{
		if (strcmp(pValue, "full") == 0)
		{
			options.m_IsMipsFull = true;

			return true;
		}
		if (strcmp(pValue, "1") == 0)
		{
			options.m_IsMipsFull = false;

			return true;
		}
		snprintf(buffer, sizeof(buffer), "mips must be full or 1");
	}
	else if (strcmp(name, "--max-lod") == 0)
	{
		uint32 value;
		if (ParseUInt32(pValue, value))
		{
			options.m_MaxLod = value;

			return true;
		}
		snprintf(
			buffer,
			sizeof(buffer),
			"max lod must be a number");
	}
	else if (strcmp(name, "--equirect") == 0)
	{
		uint32 value;
		if (ParseUInt32(pValue, value) && value != 0)
		{
			options.m_EquirectFaceSize = value;

			return true;
		}
		snprintf(
			buffer,
			sizeof(buffer),
			"equirect face size must be a number");
	}
	else if (strcmp(name, "--alpha-coverage") == 0)
	{
		if (options.m_AlphaCoverage != 0.0f)
		{
			snprintf(
				buffer,
				sizeof(buffer),
				"alpha coverage must be specified once");
		}
		else
		{
			float32 value;
			if (ParseAlphaCoverage(pValue, value))
			{
				options.m_AlphaCoverage = value;

				return true;
			}
			snprintf(
				buffer,
				sizeof(buffer),
				"alpha coverage must be a number in (0,1)");
		}
	}
	else if (strcmp(name, "--wrap") == 0)
	{
		if (strcmp(pValue, "repeat") == 0)
		{
			options.m_WrapMode = TextureFileWrapMode_t::Repeat;

			return true;
		}
		if (strcmp(pValue, "mirror") == 0)
		{
			options.m_WrapMode = TextureFileWrapMode_t::MirroredRepeat;

			return true;
		}
		if (strcmp(pValue, "clamp") == 0)
		{
			options.m_WrapMode = TextureFileWrapMode_t::ClampToEdge;

			return true;
		}
		snprintf(
			buffer,
			sizeof(buffer),
			"wrap must be repeat, mirror or clamp");
	}
	else
	{
		snprintf(buffer, sizeof(buffer), "unknown option '%s'", name);
	}

	outError = buffer;

	return false;
}

static void PrintUsage()
{
	fprintf(
		stderr,
		"usage: texgen <input.png|jpg|jpeg|dds> <output.tex>"
		" [--format=auto|argb8|bc1|bc3] [--srgb=on|off]"
		" [--mips=full|1] [--max-lod=N]"
		" [--alpha-coverage=C] [--wrap=repeat|mirror|clamp]"
		" [--equirect=N]\n"
		"       texgen --dump <file.tex>\n"
		"       texgen --version\n");
}

static int GenerateTexture(
	const char* pInputPath,
	const char* pOutputPath,
	const TextureOptions_t& options)
{
	TextureData_t texture;
	CFixedString error;
	if (!CTextureGenerator::Generate(
			pInputPath,
			options,
			texture,
			error))
	{
		return Fail(
			pInputPath,
			error.IsEmpty() ? "generation failed" : error.c_str());
	}

	CUtlVector<uint8> bytes;
	if (!CTextureSerializer::Serialize(texture, bytes))
	{
		return Fail(pOutputPath, "generated texture validation failed");
	}
	if (!WriteFile(pOutputPath, bytes))
	{
		remove(pOutputPath);

		return Fail(pOutputPath, "failed to write file");
	}

	printf(
		"%s: %ux%u, %s, %u mips, %u bytes\n",
		pOutputPath,
		unsigned(texture.m_Width),
		unsigned(texture.m_Height),
		GetFormatName(texture.m_Format),
		unsigned(texture.m_MipCount),
		unsigned(bytes.Count()));

	return 0;
}

int main(int argc, char* argv[])
{
	if (argc >= 2 && strcmp(argv[1], "--dump") == 0)
	{
		if (argc == 3)
		{
			return DumpTexture(argv[2]);
		}

		fprintf(stderr, "error: texgen: --dump takes one file\n");
		PrintUsage();

		return 2;
	}

	if (argc >= 2 && strcmp(argv[1], "--version") == 0)
	{
		if (argc == 2)
		{
			printf("texgen 1\ntexture %u\n", unsigned(s_TextureVersion));

			return 0;
		}

		fprintf(stderr, "error: texgen: --version takes no arguments\n");
		PrintUsage();

		return 2;
	}

	const char* pInputPath = CF_NULL;
	const char* pOutputPath = CF_NULL;
	TextureOptions_t options;
	for (int32 i = 1; i < argc; i++)
	{
		const char* pArgument = argv[i];
		if (strncmp(pArgument, "--", 2) == 0)
		{
			CFixedString error;
			if (!ApplyOption(pArgument, options, error))
			{
				fprintf(
					stderr,
					"error: %s: %s\n",
					pInputPath ? pInputPath : "texgen",
					error.c_str());
				PrintUsage();

				return 2;
			}

			continue;
		}
		if (!pInputPath)
		{
			pInputPath = pArgument;

			continue;
		}
		if (!pOutputPath)
		{
			pOutputPath = pArgument;

			continue;
		}
		fprintf(
			stderr,
			"error: %s: unexpected argument '%s'\n",
			pInputPath,
			pArgument);
		PrintUsage();

		return 2;
	}

	if (!pInputPath || !pOutputPath)
	{
		fprintf(
			stderr,
			"error: texgen: %s\n",
			pInputPath ? "missing output path" : "missing input path");
		PrintUsage();

		return 2;
	}

	return GenerateTexture(pInputPath, pOutputPath, options);
}
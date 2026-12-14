//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "tools/common/TextureEncode.h"
#include "renderer/texture/ColorSpace.h"
#include <math.h>
#include <string.h>

#define RGBCX_USE_SMALLER_TABLES 1
#define RGBCX_IMPLEMENTATION
#include "rgbcx/rgbcx.h"

static const uint32 s_EncodeLevel = 10;

static uint32 NextLevelSize(uint32 size)
{
	return CTextureLayout::GetMipLevelSize(size, 1);
}

static float32 DecodeChannel(uint8 value, bool isSRGB)
{
	const float32 normalized = float32(value) / 255.0f;

	return isSRGB ? CColorSpace::SRGBToLinear(normalized) : normalized;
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

void CTextureEncoder::BuildChain(
	const CUtlVector<uint8>& pixels,
	uint32 width,
	uint32 height,
	bool isSRGB,
	CUtlVector<TextureLevel_t>& outChain)
{
	TextureLevel_t base;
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
		const TextureLevel_t& source = outChain.Tail();
		TextureLevel_t next;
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

void CTextureEncoder::EncodeChainLevel(
	const TextureLevel_t& level,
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

void CTextureEncoder::WriteArgbLevel(
	const CUtlVector<uint8>& pixels,
	uint8* pOut)
{
	for (int32 i = 0; i < pixels.Count(); i += 4)
	{
		pOut[i + 0] = pixels[i + 3];
		pOut[i + 1] = pixels[i + 0];
		pOut[i + 2] = pixels[i + 1];
		pOut[i + 3] = pixels[i + 2];
	}
}

void CTextureEncoder::WriteBlockLevel(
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

bool CTextureEncoder::BuildPayload(
	const CUtlVector<TextureLevel_t>& chain,
	const TextureDesc_t& desc,
	TextureFileFormat_t::Enum format,
	bool isSRGB,
	CUtlVector<uint8>& outPayload)
{
	if (chain.Count() == 0 || desc.m_MipCount > uint32(chain.Count()))
	{
		return false;
	}

	const uint32 payloadSize =
		CTextureLayout::GetTexturePayloadByteSize(desc);
	outPayload.SetCount(int32(payloadSize));
	memset(
		outPayload.Base(),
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
		uint8* pOut = outPayload.Base() + int32(offset);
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

bool CTextureEncoder::EncodeImage(
	const CUtlVector<uint8>& pixels,
	uint32 width,
	uint32 height,
	TextureFileFormat_t::Enum format,
	bool isSRGB,
	TextureFileWrapMode_t::Enum wrapMode,
	uint32 mipCount,
	TextureData_t& outData)
{
	outData = TextureData_t();
	if (width == 0 || height == 0 ||
		int64(pixels.Count()) != int64(width) * int64(height) * 4)
	{
		return false;
	}

	CUtlVector<TextureLevel_t> chain;
	BuildChain(pixels, width, height, isSRGB, chain);
	const uint32 fullMipCount = CTextureLayout::GetFullMipCount(
		width,
		height);
	if (uint32(chain.Count()) != fullMipCount)
	{
		return false;
	}

	const uint32 encodedMipCount = mipCount == 0 || mipCount > fullMipCount
		? fullMipCount
		: mipCount;
	outData = TextureData_t(
		width,
		height,
		format,
		TextureFileKind_t::Texture2D,
		uint8(encodedMipCount),
		isSRGB ? uint8(TextureFileFlags_t::SRGB) : 0,
		0,
		wrapMode);

	TextureDesc_t desc;
	if (!outData.GetDesc(desc) ||
		!BuildPayload(chain, desc, format, isSRGB, outData.m_Payload))
	{
		outData = TextureData_t();

		return false;
	}

	return true;
}
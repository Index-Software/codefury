//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TEXTURE_GENERATOR_H
#define TEXTURE_GENERATOR_H

#pragma once

#include "platform.h"

struct TextureData_t;
class CFixedString;

struct TextureOptions_t
{
	int m_Format;
	uint32 m_MaxLod;
	int m_WrapMode;
	uint32 m_EquirectFaceSize;
	float32 m_AlphaCoverage;
	bool m_IsSRGB;
	bool m_IsMipsFull;
	bool m_IsNormalMap;
	bool m_IsLinear;
	bool m_IsSRGBSpecified;

	TextureOptions_t() :
		m_Format(0),
		m_MaxLod(0),
		m_WrapMode(0),
		m_EquirectFaceSize(0),
		m_AlphaCoverage(0.0f),
		m_IsSRGB(true),
		m_IsMipsFull(true),
		m_IsNormalMap(false),
		m_IsLinear(false),
		m_IsSRGBSpecified(false)
	{
	}
};

class CTextureGenerator
{
public:
	static bool Generate(
		const char* pPath,
		const TextureOptions_t& options,
		TextureData_t& outData,
		CFixedString& outError);
};

#endif // TEXTURE_GENERATOR_H
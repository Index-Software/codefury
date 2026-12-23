//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODEL_GENERATOR_H
#define MODEL_GENERATOR_H

#pragma once

#include "platform.h"

struct ModelData_t;
class CFixedString;

struct ModelLodMode_t
{
	enum Enum
	{
		Attributes,
		Prune,
		Sloppy,
		Foliage
	};
};

struct ModelGenerateOptions_t
{
	float32 m_Ratios[7];
	float32 m_ScreenSizes[7];
	int32 m_RatioCount;
	int32 m_ScreenSizeCount;
	ModelLodMode_t::Enum m_Mode;
	bool m_HasTangents;
	bool m_HasWindWeights;
	bool m_MergeMaterialPrimitives;
	bool m_StripSkinning;
	bool m_StripMorphs;

	ModelGenerateOptions_t() :
		m_RatioCount(0),
		m_ScreenSizeCount(0),
		m_Mode(ModelLodMode_t::Attributes),
		m_HasTangents(false),
		m_HasWindWeights(false),
		m_MergeMaterialPrimitives(false),
		m_StripSkinning(false),
		m_StripMorphs(false)
	{
		for (int32 i = 0; i < 7; i++)
		{
			m_Ratios[i] = 0.0f;
			m_ScreenSizes[i] = 0.0f;
		}
	}
};

class CModelGenerator
{
public:
	static bool Generate(
		const char* pPath,
		const ModelGenerateOptions_t& options,
		ModelData_t& outData,
		CFixedString& outError);
};

#endif // MODEL_GENERATOR_H
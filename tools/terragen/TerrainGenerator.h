//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TERRAIN_GENERATOR_H
#define TERRAIN_GENERATOR_H

#pragma once

#include "platform.h"

class CFixedString;

struct TerrainGenerateResult_t
{
	int32 m_NodeCount;
	int32 m_RegionCount;
	int32 m_RebuiltRegionCount;
	int32 m_UnchangedRegionCount;
	int32 m_DroppedCoverageNodeCount;
	int32 m_DroppedAnyCoverageNodeCount;
	uint32 m_WorldBytes;

	TerrainGenerateResult_t() :
		m_NodeCount(0),
		m_RegionCount(0),
		m_RebuiltRegionCount(0),
		m_UnchangedRegionCount(0),
		m_DroppedCoverageNodeCount(0),
		m_DroppedAnyCoverageNodeCount(0),
		m_WorldBytes(0)
	{
	}
};

class CTerrainGenerator
{
public:
	static bool Generate(
		const char* pInputPath,
		const char* pOutputPath,
		TerrainGenerateResult_t& outResult,
		CFixedString& outError);
};

#endif // TERRAIN_GENERATOR_H
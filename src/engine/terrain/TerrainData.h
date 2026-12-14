//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TERRAIN_DATA_H
#define TERRAIN_DATA_H

#pragma once

#include <string.h>

#include "platform.h"
#include "utils/AssetDatabase.h"
#include "utils/UtlVector.h"

static const uint16 s_TerrainWorldVersion = 2;
static const uint16 s_TerrainRegionVersion = 1;
static const uint32 s_TerrainNodeQuads = 32;
static const uint32 s_TerrainNodeSamples = 35;
static const uint32 s_TerrainHoleHeight = 0xFFFF;
static const uint32 s_TerrainMaxPalette = 16;
static const uint32 s_TerrainWeightsMipCount = 1;

struct TerrainDetailBlend_t
{
	enum Enum
	{
		Replace = 0,
		Multiply = 1
	};
};

struct TerrainPaletteEntry_t
{
	AssetGUID_t m_GUID;
	AssetGUID_t m_DetailNormalGUID;
	float32 m_Tiling;

	TerrainPaletteEntry_t() :
		m_Tiling(0.0f)
	{
	}
};

struct TerrainNodeRecord_t
{
	uint32 m_IX;
	uint32 m_IZ;
	uint32 m_HeightsOffset;
	uint32 m_HeightsSize;
	uint32 m_WeightsOffset;
	uint32 m_WeightsSize;
	uint32 m_BaseColorOffset;
	uint32 m_BaseColorSize;
	float32 m_MinH;
	float32 m_MaxH;
	float32 m_LodError;
	uint16 m_Reserved;
	uint8 m_Level;
	uint8 m_Flags;
	uint8 m_Palette[4];

	TerrainNodeRecord_t() :
		m_IX(0),
		m_IZ(0),
		m_HeightsOffset(0),
		m_HeightsSize(0),
		m_WeightsOffset(0),
		m_WeightsSize(0),
		m_BaseColorOffset(0),
		m_BaseColorSize(0),
		m_MinH(0.0f),
		m_MaxH(0.0f),
		m_LodError(0.0f),
		m_Reserved(0),
		m_Level(0),
		m_Flags(0)
	{
		memset(m_Palette, 0xFF, sizeof(m_Palette));
	}
};

struct TerrainWorldData_t
{
	CUtlVector<uint8> m_Payload;
	CUtlVector<TerrainPaletteEntry_t> m_Palette;
	CUtlVector<uint8> m_RegionPresent;
	CUtlVector<TerrainNodeRecord_t> m_NodeRecords;
	float32 m_SampleSpacing;
	float32 m_HeightMin;
	float32 m_HeightMax;
	uint32 m_NodesPerSide;
	uint32 m_RegionsPerSide;
	uint8 m_LevelCount;
	uint8 m_NodeQuads;
	uint8 m_RegionLevel;
	uint8 m_MaterialLevels;
	uint8 m_BaseColorMinLevel;
	uint8 m_WeightsSizeLog2;
	uint8 m_BaseColorTileSizeLog2;
	uint8 m_DetailBlend;
	uint16 m_Version;

	TerrainWorldData_t() :
		m_SampleSpacing(0.0f),
		m_HeightMin(0.0f),
		m_HeightMax(0.0f),
		m_NodesPerSide(0),
		m_RegionsPerSide(0),
		m_LevelCount(0),
		m_NodeQuads(uint8(s_TerrainNodeQuads)),
		m_RegionLevel(0),
		m_MaterialLevels(0),
		m_BaseColorMinLevel(0xFF),
		m_WeightsSizeLog2(5),
		m_BaseColorTileSizeLog2(8),
		m_DetailBlend(uint8(TerrainDetailBlend_t::Replace)),
		m_Version(s_TerrainWorldVersion)
	{
	}
};

struct TerrainRegionData_t
{
	CUtlVector<uint8> m_Payload;
	CUtlVector<TerrainNodeRecord_t> m_NodeRecords;
	uint64 m_ContentHash;
	uint32 m_RX;
	uint32 m_RZ;

	TerrainRegionData_t() :
		m_ContentHash(0),
		m_RX(0),
		m_RZ(0)
	{
	}
};

#endif // TERRAIN_DATA_H
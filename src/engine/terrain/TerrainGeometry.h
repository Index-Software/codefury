//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TERRAIN_GEOMETRY_H
#define TERRAIN_GEOMETRY_H

#pragma once

#include "platform.h"
#include "renderer/Renderer.h"
#include "utils/UtlVector.h"
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"
#include <string.h>

static const uint32 s_TerrainVertexSamples = 33;
static const uint32 s_TerrainIndexQuadrantCount = 16;

struct TerrainVertex_t
{
	int16 m_Position[4];
	uint8 m_Normal[4];

	TerrainVertex_t()
	{
		memset(m_Position, 0, sizeof(m_Position));
		memset(m_Normal, 0, sizeof(m_Normal));
	}
};

struct TerrainNodeInfo_t
{
	float32 m_MinH;
	float32 m_MaxH;
	uint32 m_Level;
	uint32 m_IX;
	uint32 m_IZ;

	TerrainNodeInfo_t() :
		m_MinH(0.0f),
		m_MaxH(0.0f),
		m_Level(0),
		m_IX(0),
		m_IZ(0)
	{
	}
};

struct TerrainSelection_t
{
	int32 m_NodeIndex;
	uint32 m_QuadrantMask;
	float32 m_SortKey;

	TerrainSelection_t() :
		m_NodeIndex(-1),
		m_QuadrantMask(0),
		m_SortKey(0.0f)
	{
	}

	TerrainSelection_t(
		int32 nodeIndex,
		uint32 quadrantMask,
		float32 sortKey) :
		m_NodeIndex(nodeIndex),
		m_QuadrantMask(quadrantMask),
		m_SortKey(sortKey)
	{
	}
};

typedef bool (*TerrainResidencyCallback_t)(
	int32 nodeIndex,
	void* pContext);

struct TerrainRequest_t
{
	int32 m_NodeIndex;
	uint32 m_Level;
	float32 m_DistanceSq;

	TerrainRequest_t() :
		m_NodeIndex(-1),
		m_Level(0),
		m_DistanceSq(0.0f)
	{
	}

	TerrainRequest_t(
		int32 nodeIndex,
		uint32 level,
		float32 distanceSq) :
		m_NodeIndex(nodeIndex),
		m_Level(level),
		m_DistanceSq(distanceSq)
	{
	}
};

class CTerrainGeometry
{
public:
	static float64 GetNodeExtent(
		uint32 level,
		float64 sampleSpacing);
	static float64 GetLevelSampleSpacing(
		uint32 level,
		float64 sampleSpacing);
	static float64 GetLevelRange(
		float64 baseRange,
		uint32 level);
	static float64 ClampBaseRange(
		float64 baseRange,
		float64 sampleSpacing);
	static void GetMorphRange(
		float64 baseRange,
		uint32 level,
		float32& outStart,
		float32& outEnd);
	static void GetDetailFadeRange(
		float64 baseRange,
		uint32 materialLevels,
		float32& outStart,
		float32& outEnd);
	static void GetBaseUvTransform(
		uint32 level,
		uint32 ix,
		uint32 iz,
		uint32 tileLevel,
		float32& outOffsetX,
		float32& outOffsetZ,
		float32& outScale);
	static void GetLayerUvParams(
		float64 nodeOriginX,
		float64 nodeOriginZ,
		float64 extent,
		const float32* pTilings,
		float32* outScales,
		float32* outOffsetX,
		float32* outOffsetZ);
	static uint16 DecodeHeightSample(
		const uint8* pData,
		uint32 offset);
	static bool LocateNode(
		float64 localX,
		float64 localZ,
		uint32 level,
		float64 sampleSpacing,
		uint32 nodesPerSide,
		uint32& outIX,
		uint32& outIZ);
	static bool SampleNodeHeight(
		const uint16* pHeights35,
		float32 minHeight,
		float32 maxHeight,
		float64 gridX,
		float64 gridZ,
		float64& outHeight);
	static bool SampleNodeNormal(
		const uint16* pHeights35,
		float32 minHeight,
		float32 maxHeight,
		float64 spacing,
		float64 gridX,
		float64 gridZ,
		CVector3& outNormal);
	static void BuildIndexBuffer(CUtlVector<uint16>& outIndices);
	static float32 MorphHeight(
		const float32* pHeights,
		uint32 gridX,
		uint32 gridZ);
	static void BuildNodeVertices(
		const float32* pHeights35,
		float32 minHeight,
		float32 maxHeight,
		float32 spacing,
		TerrainVertex_t* outVertices);
	static bool BuildNodeGrid(
		const CUtlVector<TerrainNodeInfo_t>& nodes,
		uint32 nodesPerSide,
		CUtlVector<int32>& outGrid,
		CUtlVector<uint32>& outLevelOffsets,
		int32& outErrorNodeIndex);
	static bool FindNode(
		const CUtlVector<int32>& nodeGrid,
		const CUtlVector<uint32>& levelOffsets,
		uint32 nodesPerSide,
		uint32 level,
		uint32 ix,
		uint32 iz,
		int32& outNodeIndex);
	static void SelectNodes(
		const CUtlVector<TerrainNodeInfo_t>& nodes,
		const CUtlVector<int32>& nodeGrid,
		const CUtlVector<uint32>& levelOffsets,
		uint32 nodesPerSide,
		float64 sampleSpacing,
		const CVector3d& terrainOrigin,
		const CVector3d& cameraPosition,
		const Plane_t* pFrustumPlanes,
		float64 baseRange,
		CUtlVector<TerrainSelection_t>& outSelections);
	static void SelectNodesResident(
		const CUtlVector<TerrainNodeInfo_t>& nodes,
		const CUtlVector<int32>& nodeGrid,
		const CUtlVector<uint32>& levelOffsets,
		uint32 nodesPerSide,
		float64 sampleSpacing,
		const CVector3d& terrainOrigin,
		const CVector3d& cameraPosition,
		const Plane_t* pFrustumPlanes,
		float64 baseRange,
		uint32 minLevel,
		TerrainResidencyCallback_t pIsResident,
		void* pResidencyContext,
		CUtlVector<TerrainSelection_t>& outSelections,
		CUtlVector<TerrainRequest_t>& outRequests);
	static int32 FindLruVictim(
		const CUtlVector<int32>& slotIndices,
		const CUtlVector<uint32>& lastUsedFrames,
		const CUtlVector<uint8>& pinFlags,
		uint32 currentFrame,
		uint32 minAgeFrames);
};

#endif // TERRAIN_GEOMETRY_H
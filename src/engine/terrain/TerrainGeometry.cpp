//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "terrain/TerrainGeometry.h"
#include "terrain/TerrainData.h"
#include "mathsfury/Maths.h"
#include <math.h>

static const float32 s_EncodedShortMax = 32767.0f;
static const float32 s_EncodedByteMax = 255.0f;

static uint32 Log2(uint32 value)
{
	uint32 result = 0;
	while ((uint32(1) << result) < value)
	{
		result++;
	}

	return result;
}

static bool IsPowerOfTwo(uint32 value)
{
	return value != 0 && (value & (value - 1)) == 0;
}

static int16 EncodeShort(float32 value)
{
	if (!(value > 0.0f))
	{
		return 0;
	}

	if (value >= 1.0f)
	{
		return int16(s_EncodedShortMax);
	}

	return int16(value * s_EncodedShortMax + 0.5f);
}

static uint8 EncodeByte(float32 value)
{
	if (!(value > 0.0f))
	{
		return 0;
	}

	if (value >= 1.0f)
	{
		return uint8(s_EncodedByteMax);
	}

	return uint8(value * s_EncodedByteMax + 0.5f);
}

static float32 Height35(
	const float32* pHeights35,
	uint32 sampleX,
	uint32 sampleZ)
{
	return pHeights35[sampleZ * s_TerrainNodeSamples + sampleX];
}

static float32 ToMetres(
	float32 normalizedHeight,
	float32 minHeight,
	float32 maxHeight)
{
	return minHeight + normalizedHeight * (maxHeight - minHeight);
}

static float64 BlockHeightMetres(
	const uint16* pHeights35,
	uint32 sampleX,
	uint32 sampleZ,
	float32 minHeight,
	float32 maxHeight)
{
	uint32 quantized = uint32(
		pHeights35[sampleZ * s_TerrainNodeSamples + sampleX]);
	if (quantized > 65534)
	{
		quantized = 65534;
	}

	return float64(minHeight) +
		(float64(quantized) / 65534.0) *
		(float64(maxHeight) - float64(minHeight));
}

static void GetQuadCell(
	float64 gridX,
	float64 gridZ,
	uint32& outGX,
	uint32& outGZ,
	float64& outFX,
	float64& outFZ)
{
	outGX = uint32(floor(gridX));
	outFX = gridX - float64(outGX);
	if (outGX >= s_TerrainNodeQuads)
	{
		outGX = s_TerrainNodeQuads - 1;
		outFX = 1.0;
	}

	outGZ = uint32(floor(gridZ));
	outFZ = gridZ - float64(outGZ);
	if (outGZ >= s_TerrainNodeQuads)
	{
		outGZ = s_TerrainNodeQuads - 1;
		outFZ = 1.0;
	}
}

static CVector3 GetVertexNormal35(
	const uint16* pHeights35,
	float32 minHeight,
	float32 maxHeight,
	float64 spacing,
	uint32 vertexX,
	uint32 vertexZ)
{
	const uint32 sampleX = vertexX + 1;
	const uint32 sampleZ = vertexZ + 1;
	const float64 heightLeft = BlockHeightMetres(
		pHeights35,
		sampleX - 1,
		sampleZ,
		minHeight,
		maxHeight);
	const float64 heightRight = BlockHeightMetres(
		pHeights35,
		sampleX + 1,
		sampleZ,
		minHeight,
		maxHeight);
	const float64 heightUp = BlockHeightMetres(
		pHeights35,
		sampleX,
		sampleZ - 1,
		minHeight,
		maxHeight);
	const float64 heightDown = BlockHeightMetres(
		pHeights35,
		sampleX,
		sampleZ + 1,
		minHeight,
		maxHeight);
	const float64 normalX = -(heightRight - heightLeft);
	const float64 normalY = 2.0 * spacing;
	const float64 normalZ = -(heightDown - heightUp);
	const float64 length = sqrt(
		normalX * normalX + normalY * normalY + normalZ * normalZ);
	if (length > 0.000001)
	{
		return CVector3(
			float32(normalX / length),
			float32(normalY / length),
			float32(normalZ / length));
	}

	return CVector3(0.0f, 1.0f, 0.0f);
}

static bool IsValidGridPosition(float64 gridX, float64 gridZ)
{
	const float64 maxGrid = float64(s_TerrainNodeQuads);

	return gridX >= 0.0 && gridX <= maxGrid &&
		gridZ >= 0.0 && gridZ <= maxGrid;
}

struct TerrainAabb_t
{
	CVector3d m_Min;
	CVector3d m_Max;
};

static TerrainAabb_t GetNodeAabb(
	const TerrainNodeInfo_t& node,
	const CVector3d& terrainOrigin,
	float64 sampleSpacing)
{
	const float64 extent = CTerrainGeometry::GetNodeExtent(
		node.m_Level,
		sampleSpacing);
	TerrainAabb_t aabb;
	aabb.m_Min = terrainOrigin + CVector3d(
		float64(node.m_IX) * extent,
		float64(node.m_MinH),
		float64(node.m_IZ) * extent);
	aabb.m_Max = aabb.m_Min + CVector3d(
		extent,
		float64(node.m_MaxH) - float64(node.m_MinH),
		extent);

	return aabb;
}

static float64 ClampDouble(
	float64 value,
	float64 minValue,
	float64 maxValue)
{
	if (value < minValue)
	{
		return minValue;
	}

	if (value > maxValue)
	{
		return maxValue;
	}

	return value;
}

static float64 DistanceSqToAabb(
	const CVector3d& point,
	const TerrainAabb_t& aabb)
{
	float64 distanceSq = 0.0;
	const float64 closest[3] =
	{
		ClampDouble(point.m_X, aabb.m_Min.m_X, aabb.m_Max.m_X),
		ClampDouble(point.m_Y, aabb.m_Min.m_Y, aabb.m_Max.m_Y),
		ClampDouble(point.m_Z, aabb.m_Min.m_Z, aabb.m_Max.m_Z)
	};
	const float64 pointComponents[3] = { point.m_X, point.m_Y, point.m_Z };
	for (int32 i = 0; i < 3; i++)
	{
		const float64 delta = pointComponents[i] - closest[i];
		distanceSq += delta * delta;
	}

	return distanceSq;
}

static bool FrustumIntersectsAabb(
	const TerrainAabb_t& aabb,
	const CVector3d& cameraPosition,
	const Plane_t* pPlanes)
{
	const CVector3 center = ((aabb.m_Min + aabb.m_Max) * 0.5 -
		cameraPosition).ToVector3();
	const CVector3 extent = ((aabb.m_Max - aabb.m_Min) * 0.5).ToVector3();
	for (int32 i = 0; i < 6; i++)
	{
		const Plane_t& plane = pPlanes[i];
		const float32 radius =
			extent.m_X * CMaths::Abs(plane.m_Normal.m_X) +
			extent.m_Y * CMaths::Abs(plane.m_Normal.m_Y) +
			extent.m_Z * CMaths::Abs(plane.m_Normal.m_Z);
		const float32 distance =
			plane.m_Normal.Dot(center) + plane.m_Distance;
		if (distance + radius < 0.0f)
		{
			return false;
		}
	}

	return true;
}

struct SelectionContext_t
{
	const CUtlVector<TerrainNodeInfo_t>* m_pNodes;
	const CUtlVector<int32>* m_pNodeGrid;
	const CUtlVector<uint32>* m_pLevelOffsets;
	CUtlVector<TerrainSelection_t>* m_pSelections;
	CUtlVector<TerrainRequest_t>* m_pRequests;
	const Plane_t* m_pFrustumPlanes;
	TerrainResidencyCallback_t m_pIsResident;
	void* m_pResidencyContext;
	CVector3d m_TerrainOrigin;
	CVector3d m_CameraPosition;
	float64 m_SampleSpacing;
	float64 m_BaseRange;
	uint32 m_NodesPerSide;
	uint32 m_MinLevel;
};

static void AddSelection(
	SelectionContext_t& context,
	int32 nodeIndex,
	uint32 quadrantMask,
	const TerrainAabb_t& aabb)
{
	const float64 distanceSq = DistanceSqToAabb(
		context.m_CameraPosition,
		aabb);
	context.m_pSelections->AddToTail(TerrainSelection_t(
		nodeIndex,
		quadrantMask,
		float32(distanceSq)));
}

static bool IsNodeResident(
	SelectionContext_t& context,
	int32 nodeIndex)
{
	return !context.m_pIsResident ||
		context.m_pIsResident(nodeIndex, context.m_pResidencyContext);
}

static void AddRequest(
	SelectionContext_t& context,
	int32 nodeIndex,
	const TerrainAabb_t& aabb)
{
	if (!context.m_pRequests)
	{
		return;
	}

	for (int32 i = 0; i < context.m_pRequests->Count(); i++)
	{
		if ((*context.m_pRequests)[i].m_NodeIndex == nodeIndex)
		{
			return;
		}
	}

	const float64 distanceSq = DistanceSqToAabb(
		context.m_CameraPosition,
		aabb);
	context.m_pRequests->AddToTail(TerrainRequest_t(
		nodeIndex,
		(*context.m_pNodes)[nodeIndex].m_Level,
		float32(distanceSq)));
}

static void SelectNode(
	SelectionContext_t& context,
	int32 nodeIndex)
{
	const TerrainNodeInfo_t& node = (*context.m_pNodes)[nodeIndex];
	const TerrainAabb_t aabb = GetNodeAabb(
		node,
		context.m_TerrainOrigin,
		context.m_SampleSpacing);
	if (context.m_pFrustumPlanes &&
		!FrustumIntersectsAabb(
			aabb,
			context.m_CameraPosition,
			context.m_pFrustumPlanes))
	{
		return;
	}

	const float64 range = CTerrainGeometry::GetLevelRange(
		context.m_BaseRange,
		node.m_Level);
	const float64 rangeSq = range * range;
	if (DistanceSqToAabb(context.m_CameraPosition, aabb) > rangeSq)
	{
		return;
	}

	if (!IsNodeResident(context, nodeIndex))
	{
		AddRequest(context, nodeIndex, aabb);

		return;
	}

	if (node.m_Level <= context.m_MinLevel)
	{
		AddSelection(context, nodeIndex, 0xF, aabb);

		return;
	}

	const uint32 childLevel = node.m_Level - 1;
	const float64 childRange = CTerrainGeometry::GetLevelRange(
		context.m_BaseRange,
		childLevel);
	const float64 childRangeSq = childRange * childRange;
	int32 childIndices[4];
	bool childInRange[4];
	bool childInFrustum[4];
	TerrainAabb_t childAabbs[4];
	bool hasChildInRange = false;
	for (uint32 quadrantZ = 0; quadrantZ < 2; quadrantZ++)
	{
		for (uint32 quadrantX = 0; quadrantX < 2; quadrantX++)
		{
			const uint32 quadrant = quadrantZ * 2 + quadrantX;
			int32 childIndex = -1;
			childIndices[quadrant] = -1;
			childInRange[quadrant] = false;
			childInFrustum[quadrant] = false;
			if (!CTerrainGeometry::FindNode(
					*context.m_pNodeGrid,
					*context.m_pLevelOffsets,
					context.m_NodesPerSide,
					childLevel,
					node.m_IX * 2 + quadrantX,
					node.m_IZ * 2 + quadrantZ,
					childIndex))
			{
				continue;
			}

			childIndices[quadrant] = childIndex;
			childAabbs[quadrant] = GetNodeAabb(
				(*context.m_pNodes)[childIndex],
				context.m_TerrainOrigin,
				context.m_SampleSpacing);
			childInFrustum[quadrant] = !context.m_pFrustumPlanes ||
				FrustumIntersectsAabb(
					childAabbs[quadrant],
					context.m_CameraPosition,
					context.m_pFrustumPlanes);
			if (DistanceSqToAabb(
					context.m_CameraPosition,
					childAabbs[quadrant]) <= childRangeSq)
			{
				childInRange[quadrant] = true;
				hasChildInRange = true;
			}
		}
	}

	if (!hasChildInRange)
	{
		AddSelection(context, nodeIndex, 0xF, aabb);

		return;
	}

	bool hasMissingChild = false;
	for (uint32 quadrant = 0; quadrant < 4; quadrant++)
	{
		if (childIndices[quadrant] >= 0 &&
			childInRange[quadrant] &&
			childInFrustum[quadrant] &&
			!IsNodeResident(context, childIndices[quadrant]))
		{
			hasMissingChild = true;

			break;
		}
	}

	if (hasMissingChild)
	{
		AddSelection(context, nodeIndex, 0xF, aabb);
		for (uint32 quadrant = 0; quadrant < 4; quadrant++)
		{
			if (childIndices[quadrant] >= 0 &&
				childInRange[quadrant] &&
				childInFrustum[quadrant] &&
				!IsNodeResident(context, childIndices[quadrant]))
			{
				AddRequest(
					context,
					childIndices[quadrant],
					childAabbs[quadrant]);
			}
		}

		return;
	}

	uint32 quadrantMask = 0;
	for (uint32 quadrant = 0; quadrant < 4; quadrant++)
	{
		if (childInRange[quadrant] &&
			childInFrustum[quadrant] &&
			childIndices[quadrant] >= 0)
		{
			SelectNode(context, childIndices[quadrant]);
		}
		else if (!childInRange[quadrant])
		{
			quadrantMask |= uint32(1) << quadrant;
		}
	}

	if (quadrantMask != 0)
	{
		AddSelection(context, nodeIndex, quadrantMask, aabb);
	}
}

float64 CTerrainGeometry::GetNodeExtent(
	uint32 level,
	float64 sampleSpacing)
{
	return float64(s_TerrainNodeQuads) *
		float64(uint32(1) << level) *
		sampleSpacing;
}

float64 CTerrainGeometry::GetLevelSampleSpacing(
	uint32 level,
	float64 sampleSpacing)
{
	return sampleSpacing * float64(uint32(1) << level);
}

float64 CTerrainGeometry::GetLevelRange(
	float64 baseRange,
	uint32 level)
{
	return baseRange * float64(uint32(1) << level);
}

float64 CTerrainGeometry::ClampBaseRange(
	float64 baseRange,
	float64 sampleSpacing)
{
	const float64 minRange = 1.5 * sqrt(2.0) *
		GetNodeExtent(0, sampleSpacing);
	if (!(baseRange >= minRange))
	{
		return minRange;
	}

	return baseRange;
}

void CTerrainGeometry::GetMorphRange(
	float64 baseRange,
	uint32 level,
	float32& outStart,
	float32& outEnd)
{
	const float64 end = GetLevelRange(baseRange, level);
	const float64 previous = level == 0
		? 0.0
		: GetLevelRange(baseRange, level - 1);
	outStart = float32(previous + (end - previous) * 0.7);
	outEnd = float32(end);
}

void CTerrainGeometry::GetDetailFadeRange(
	float64 baseRange,
	uint32 materialLevels,
	float32& outStart,
	float32& outEnd)
{
	if (materialLevels == 0)
	{
		outStart = 0.0f;
		outEnd = 0.0f;

		return;
	}

	const float64 end = GetLevelRange(baseRange, materialLevels - 1);
	outEnd = float32(end);
	outStart = float32(end * 0.6);
}

void CTerrainGeometry::GetBaseUvTransform(
	uint32 level,
	uint32 ix,
	uint32 iz,
	uint32 tileLevel,
	float32& outOffsetX,
	float32& outOffsetZ,
	float32& outScale)
{
	outOffsetX = 0.0f;
	outOffsetZ = 0.0f;
	outScale = 1.0f;
	if (tileLevel == 0xFF || level >= tileLevel)
	{
		return;
	}

	const uint32 diff = tileLevel - level;
	const uint32 mask = (uint32(1) << diff) - 1;
	outScale = 1.0f / float32(uint32(1) << diff);
	outOffsetX = float32(ix & mask) * outScale;
	outOffsetZ = float32(iz & mask) * outScale;
}

void CTerrainGeometry::GetLayerUvParams(
	float64 nodeOriginX,
	float64 nodeOriginZ,
	float64 extent,
	const float32* pTilings,
	float32* outScales,
	float32* outOffsetX,
	float32* outOffsetZ)
{
	// Tiling is repeats per metre (layer period is 1 / tiling metres)
	for (uint32 slot = 0; slot < 4; slot++)
	{
		const float64 tiling = pTilings ? float64(pTilings[slot]) : 0.0;
		if (!(tiling > 0.0))
		{
			outScales[slot] = 0.0f;
			outOffsetX[slot] = 0.0f;
			outOffsetZ[slot] = 0.0f;

			continue;
		}

		const float64 scaledX = nodeOriginX * tiling;
		const float64 scaledZ = nodeOriginZ * tiling;
		outScales[slot] = float32(extent * tiling);
		outOffsetX[slot] = float32(scaledX - floor(scaledX));
		outOffsetZ[slot] = float32(scaledZ - floor(scaledZ));
	}
}

uint16 CTerrainGeometry::DecodeHeightSample(
	const uint8* pData,
	uint32 offset)
{
	return uint16(pData[offset]) |
		uint16(uint16(pData[offset + 1]) << 8);
}

void CTerrainGeometry::BuildIndexBuffer(
	CUtlVector<uint16>& outIndices)
{
	const uint32 indexCount = s_TerrainNodeQuads * s_TerrainNodeQuads * 6;
	outIndices.SetCount(int32(indexCount));
	uint32 cursor = 0;
	for (uint32 quadrantZ = 0; quadrantZ < 2; quadrantZ++)
	{
		for (uint32 quadrantX = 0; quadrantX < 2; quadrantX++)
		{
			for (uint32 gz = quadrantZ * s_TerrainIndexQuadrantCount;
				gz < (quadrantZ + 1) * s_TerrainIndexQuadrantCount;
				gz++)
			{
				for (uint32 gx = quadrantX * s_TerrainIndexQuadrantCount;
					gx < (quadrantX + 1) *
						s_TerrainIndexQuadrantCount;
					gx++)
				{
					const uint32 v00 = gz * s_TerrainVertexSamples + gx;
					const uint32 v10 = v00 + 1;
					const uint32 v01 = v00 + s_TerrainVertexSamples;
					const uint32 v11 = v01 + 1;
					outIndices[cursor++] = uint16(v00);
					outIndices[cursor++] = uint16(v01);
					outIndices[cursor++] = uint16(v11);
					outIndices[cursor++] = uint16(v00);
					outIndices[cursor++] = uint16(v11);
					outIndices[cursor++] = uint16(v10);
				}
			}
		}
	}
}

float32 CTerrainGeometry::MorphHeight(
	const float32* pHeights,
	uint32 gridX,
	uint32 gridZ)
{
	const bool isOddX = (gridX & 1) != 0;
	const bool isOddZ = (gridZ & 1) != 0;
	if (isOddX && isOddZ)
	{
		const float32 h00 = pHeights[
			(gridZ - 1) * s_TerrainVertexSamples + (gridX - 1)];
		const float32 h11 = pHeights[
			(gridZ + 1) * s_TerrainVertexSamples + (gridX + 1)];

		return (h00 + h11) * 0.5f;
	}

	if (isOddX)
	{
		const float32 hLeft = pHeights[
			gridZ * s_TerrainVertexSamples + (gridX - 1)];
		const float32 hRight = pHeights[
			gridZ * s_TerrainVertexSamples + (gridX + 1)];

		return (hLeft + hRight) * 0.5f;
	}

	if (isOddZ)
	{
		const float32 hUp = pHeights[
			(gridZ - 1) * s_TerrainVertexSamples + gridX];
		const float32 hDown = pHeights[
			(gridZ + 1) * s_TerrainVertexSamples + gridX];

		return (hUp + hDown) * 0.5f;
	}

	return pHeights[gridZ * s_TerrainVertexSamples + gridX];
}

void CTerrainGeometry::BuildNodeVertices(
	const float32* pHeights35,
	float32 minHeight,
	float32 maxHeight,
	float32 spacing,
	TerrainVertex_t* outVertices)
{
	CUtlVector<float32> heights33;
	heights33.SetCount(int32(
		s_TerrainVertexSamples * s_TerrainVertexSamples));
	for (uint32 gz = 0; gz < s_TerrainVertexSamples; gz++)
	{
		for (uint32 gx = 0; gx < s_TerrainVertexSamples; gx++)
		{
			heights33[gz * s_TerrainVertexSamples + gx] =
				Height35(pHeights35, gx + 1, gz + 1);
		}
	}

	for (uint32 gz = 0; gz < s_TerrainVertexSamples; gz++)
	{
		for (uint32 gx = 0; gx < s_TerrainVertexSamples; gx++)
		{
			TerrainVertex_t& vertex =
				outVertices[gz * s_TerrainVertexSamples + gx];
			const float32 normalizedHeight =
				Height35(pHeights35, gx + 1, gz + 1);
			vertex.m_Position[0] = EncodeShort(
				float32(gx) / float32(s_TerrainNodeQuads));
			vertex.m_Position[1] = EncodeShort(normalizedHeight);
			vertex.m_Position[2] = EncodeShort(
				float32(gz) / float32(s_TerrainNodeQuads));
			vertex.m_Position[3] = EncodeShort(MorphHeight(
				heights33.Base(),
				gx,
				gz));
			const float32 heightLeft = ToMetres(
				Height35(pHeights35, gx, gz + 1),
				minHeight,
				maxHeight);
			const float32 heightRight = ToMetres(
				Height35(pHeights35, gx + 2, gz + 1),
				minHeight,
				maxHeight);
			const float32 heightUp = ToMetres(
				Height35(pHeights35, gx + 1, gz),
				minHeight,
				maxHeight);
			const float32 heightDown = ToMetres(
				Height35(pHeights35, gx + 1, gz + 2),
				minHeight,
				maxHeight);
			CVector3 normal(
				-(heightRight - heightLeft),
				2.0f * spacing,
				-(heightDown - heightUp));
			const float32 length = CMaths::Sqrt(normal.Dot(normal));
			if (length > 0.000001f)
			{
				normal.m_X /= length;
				normal.m_Y /= length;
				normal.m_Z /= length;
			}
			else
			{
				normal = CVector3(0.0f, 1.0f, 0.0f);
			}

			vertex.m_Normal[0] = EncodeByte(normal.m_X * 0.5f + 0.5f);
			vertex.m_Normal[1] = EncodeByte(normal.m_Y * 0.5f + 0.5f);
			vertex.m_Normal[2] = EncodeByte(normal.m_Z * 0.5f + 0.5f);
			vertex.m_Normal[3] = uint8(s_EncodedByteMax);
		}
	}
}

bool CTerrainGeometry::LocateNode(
	float64 localX,
	float64 localZ,
	uint32 level,
	float64 sampleSpacing,
	uint32 nodesPerSide,
	uint32& outIX,
	uint32& outIZ)
{
	outIX = 0;
	outIZ = 0;
	if (!IsPowerOfTwo(nodesPerSide) ||
		level > Log2(nodesPerSide) ||
		!(sampleSpacing > 0.0) ||
		!(localX >= 0.0) ||
		!(localZ >= 0.0))
	{
		return false;
	}

	const float64 extent = GetNodeExtent(level, sampleSpacing);
	const uint32 side = nodesPerSide >> level;
	const float64 worldExtent = extent * float64(side);
	if (localX > worldExtent || localZ > worldExtent)
	{
		return false;
	}

	outIX = uint32(floor(localX / extent));
	if (outIX >= side)
	{
		outIX = side - 1;
	}

	outIZ = uint32(floor(localZ / extent));
	if (outIZ >= side)
	{
		outIZ = side - 1;
	}

	return true;
}

bool CTerrainGeometry::SampleNodeHeight(
	const uint16* pHeights35,
	float32 minHeight,
	float32 maxHeight,
	float64 gridX,
	float64 gridZ,
	float64& outHeight)
{
	if (!pHeights35 || !IsValidGridPosition(gridX, gridZ))
	{
		return false;
	}

	uint32 gx = 0;
	uint32 gz = 0;
	float64 fx = 0.0;
	float64 fz = 0.0;
	GetQuadCell(gridX, gridZ, gx, gz, fx, fz);
	const float64 height00 = BlockHeightMetres(
		pHeights35,
		gx + 1,
		gz + 1,
		minHeight,
		maxHeight);
	const float64 height10 = BlockHeightMetres(
		pHeights35,
		gx + 2,
		gz + 1,
		minHeight,
		maxHeight);
	const float64 height01 = BlockHeightMetres(
		pHeights35,
		gx + 1,
		gz + 2,
		minHeight,
		maxHeight);
	const float64 height11 = BlockHeightMetres(
		pHeights35,
		gx + 2,
		gz + 2,
		minHeight,
		maxHeight);
	if (fz >= fx)
	{
		outHeight = height00 +
			fz * (height01 - height00) +
			fx * (height11 - height01);
	}
	else
	{
		outHeight = height00 +
			fx * (height10 - height00) +
			fz * (height11 - height10);
	}

	return true;
}

bool CTerrainGeometry::SampleNodeNormal(
	const uint16* pHeights35,
	float32 minHeight,
	float32 maxHeight,
	float64 spacing,
	float64 gridX,
	float64 gridZ,
	CVector3& outNormal)
{
	if (!pHeights35 ||
		!IsValidGridPosition(gridX, gridZ) ||
		!(spacing > 0.0))
	{
		return false;
	}

	uint32 gx = 0;
	uint32 gz = 0;
	float64 fx = 0.0;
	float64 fz = 0.0;
	GetQuadCell(gridX, gridZ, gx, gz, fx, fz);
	const CVector3 normal00 = GetVertexNormal35(
		pHeights35,
		minHeight,
		maxHeight,
		spacing,
		gx,
		gz);
	const CVector3 normal10 = GetVertexNormal35(
		pHeights35,
		minHeight,
		maxHeight,
		spacing,
		gx + 1,
		gz);
	const CVector3 normal01 = GetVertexNormal35(
		pHeights35,
		minHeight,
		maxHeight,
		spacing,
		gx,
		gz + 1);
	const CVector3 normal11 = GetVertexNormal35(
		pHeights35,
		minHeight,
		maxHeight,
		spacing,
		gx + 1,
		gz + 1);
	CVector3 normal;
	if (fz >= fx)
	{
		normal = normal00 * float32(1.0 - fz) +
			normal01 * float32(fz - fx) +
			normal11 * float32(fx);
	}
	else
	{
		normal = normal00 * float32(1.0 - fx) +
			normal10 * float32(fx - fz) +
			normal11 * float32(fz);
	}

	const float32 length = normal.Length();
	if (length > 0.000001f)
	{
		normal.m_X /= length;
		normal.m_Y /= length;
		normal.m_Z /= length;
	}
	else
	{
		normal = CVector3(0.0f, 1.0f, 0.0f);
	}

	outNormal = normal;

	return true;
}

bool CTerrainGeometry::BuildNodeGrid(
	const CUtlVector<TerrainNodeInfo_t>& nodes,
	uint32 nodesPerSide,
	CUtlVector<int32>& outGrid,
	CUtlVector<uint32>& outLevelOffsets,
	int32& outErrorNodeIndex)
{
	outErrorNodeIndex = -1;
	if (!IsPowerOfTwo(nodesPerSide))
	{
		return false;
	}

	const uint32 levelCount = Log2(nodesPerSide) + 1;
	outLevelOffsets.SetCount(int32(levelCount));
	uint32 total = 0;
	for (uint32 level = 0; level < levelCount; level++)
	{
		const uint32 side = nodesPerSide >> level;
		outLevelOffsets[level] = total;
		total += side * side;
	}

	outGrid.SetCount(int32(total));
	for (uint32 i = 0; i < total; i++)
	{
		outGrid[i] = -1;
	}

	for (int32 i = 0; i < nodes.Count(); i++)
	{
		const TerrainNodeInfo_t& node = nodes[i];
		if (node.m_Level >= levelCount)
		{
			outErrorNodeIndex = i;

			return false;
		}

		const uint32 side = nodesPerSide >> node.m_Level;
		if (node.m_IX >= side || node.m_IZ >= side)
		{
			outErrorNodeIndex = i;

			return false;
		}

		const uint32 cell = outLevelOffsets[node.m_Level] +
			node.m_IZ * side + node.m_IX;
		if (outGrid[cell] != -1)
		{
			outErrorNodeIndex = i;

			return false;
		}

		outGrid[cell] = i;
	}

	for (uint32 i = 0; i < total; i++)
	{
		if (outGrid[i] == -1)
		{
			return false;
		}
	}

	return true;
}

bool CTerrainGeometry::FindNode(
	const CUtlVector<int32>& nodeGrid,
	const CUtlVector<uint32>& levelOffsets,
	uint32 nodesPerSide,
	uint32 level,
	uint32 ix,
	uint32 iz,
	int32& outNodeIndex)
{
	outNodeIndex = -1;
	if (level >= uint32(levelOffsets.Count()) ||
		!IsPowerOfTwo(nodesPerSide) ||
		level > Log2(nodesPerSide))
	{
		return false;
	}

	const uint32 side = nodesPerSide >> level;
	if (ix >= side || iz >= side)
	{
		return false;
	}

	const uint32 cell = levelOffsets[level] + iz * side + ix;
	if (cell >= uint32(nodeGrid.Count()))
	{
		return false;
	}

	outNodeIndex = nodeGrid[cell];

	return outNodeIndex >= 0;
}

static bool RequestComesFirst(
	const TerrainRequest_t& first,
	const TerrainRequest_t& second)
{
	if (first.m_Level != second.m_Level)
	{
		return first.m_Level > second.m_Level;
	}

	if (first.m_DistanceSq != second.m_DistanceSq)
	{
		return first.m_DistanceSq < second.m_DistanceSq;
	}

	return first.m_NodeIndex < second.m_NodeIndex;
}

static void SortRequests(CUtlVector<TerrainRequest_t>& requests)
{
	for (int32 i = 1; i < requests.Count(); i++)
	{
		const TerrainRequest_t request = requests[i];
		int32 j = i - 1;
		while (j >= 0 && RequestComesFirst(request, requests[j]))
		{
			requests[j + 1] = requests[j];
			j--;
		}

		requests[j + 1] = request;
	}
}

static void SelectNodesInternal(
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
	CUtlVector<TerrainSelection_t>* pSelections,
	CUtlVector<TerrainRequest_t>* pRequests)
{
	pSelections->RemoveAll();
	if (pRequests)
	{
		pRequests->RemoveAll();
	}

	if (!IsPowerOfTwo(nodesPerSide))
	{
		return;
	}

	SelectionContext_t context;
	context.m_pNodes = &nodes;
	context.m_pNodeGrid = &nodeGrid;
	context.m_pLevelOffsets = &levelOffsets;
	context.m_pSelections = pSelections;
	context.m_pRequests = pRequests;
	context.m_pFrustumPlanes = pFrustumPlanes;
	context.m_pIsResident = pIsResident;
	context.m_pResidencyContext = pResidencyContext;
	context.m_TerrainOrigin = terrainOrigin;
	context.m_CameraPosition = cameraPosition;
	context.m_SampleSpacing = sampleSpacing;
	context.m_BaseRange = CTerrainGeometry::ClampBaseRange(
		baseRange,
		sampleSpacing);
	context.m_NodesPerSide = nodesPerSide;
	const uint32 rootLevel = Log2(nodesPerSide);
	context.m_MinLevel = minLevel < rootLevel ? minLevel : rootLevel;
	int32 rootIndex = -1;
	if (CTerrainGeometry::FindNode(
			nodeGrid,
			levelOffsets,
			nodesPerSide,
			rootLevel,
			0,
			0,
			rootIndex))
	{
		SelectNode(context, rootIndex);
	}

	if (pRequests)
	{
		SortRequests(*pRequests);
	}
}

void CTerrainGeometry::SelectNodes(
	const CUtlVector<TerrainNodeInfo_t>& nodes,
	const CUtlVector<int32>& nodeGrid,
	const CUtlVector<uint32>& levelOffsets,
	uint32 nodesPerSide,
	float64 sampleSpacing,
	const CVector3d& terrainOrigin,
	const CVector3d& cameraPosition,
	const Plane_t* pFrustumPlanes,
	float64 baseRange,
	CUtlVector<TerrainSelection_t>& outSelections)
{
	SelectNodesInternal(
		nodes,
		nodeGrid,
		levelOffsets,
		nodesPerSide,
		sampleSpacing,
		terrainOrigin,
		cameraPosition,
		pFrustumPlanes,
		baseRange,
		0,
		CF_NULL,
		CF_NULL,
		&outSelections,
		CF_NULL);
}

void CTerrainGeometry::SelectNodesResident(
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
	CUtlVector<TerrainRequest_t>& outRequests)
{
	SelectNodesInternal(
		nodes,
		nodeGrid,
		levelOffsets,
		nodesPerSide,
		sampleSpacing,
		terrainOrigin,
		cameraPosition,
		pFrustumPlanes,
		baseRange,
		minLevel,
		pIsResident,
		pResidencyContext,
		&outSelections,
		&outRequests);
}

int32 CTerrainGeometry::FindLruVictim(
	const CUtlVector<int32>& slotIndices,
	const CUtlVector<uint32>& lastUsedFrames,
	const CUtlVector<uint8>& pinFlags,
	uint32 currentFrame,
	uint32 minAgeFrames)
{
	int32 victim = -1;
	uint32 victimFrame = 0xFFFFFFFF;
	const int32 count = slotIndices.Count() < lastUsedFrames.Count()
		? slotIndices.Count()
		: lastUsedFrames.Count();
	for (int32 i = 0; i < count; i++)
	{
		if (slotIndices[i] < 0 ||
			(i < pinFlags.Count() && pinFlags[i] != 0) ||
			lastUsedFrames[i] == currentFrame ||
			lastUsedFrames[i] > currentFrame ||
			currentFrame - lastUsedFrames[i] < minAgeFrames)
		{
			continue;
		}

		if (lastUsedFrames[i] < victimFrame)
		{
			victimFrame = lastUsedFrames[i];
			victim = i;
		}
	}

	return victim;
}
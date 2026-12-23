//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ecs/components/ScatterPlacement.h"
#include "ecs/components/Scatter.h"
#include "mathsfury/Maths.h"
#include "utils/Hash.h"
#include <math.h>

static uint32 ScatterCellIndex(int32 cellX, int32 cellZ)
{
	return (uint32(cellX) * 73856093u) ^ (uint32(cellZ) * 19349663u);
}

CVector3 ScatterPlacement::ComputeUp(
	const CVector3& normal,
	float32 alignToGround)
{
	if (alignToGround <= 0.0f || !(normal.LengthSq() > 0.0f) || normal.m_Y <= 0.0f)
	{
		return CVector3(0.0f, 1.0f, 0.0f);
	}

	if (alignToGround > 1.0f)
	{
		alignToGround = 1.0f;
	}

	CVector3 normalizedNormal = normal;
	normalizedNormal *= 1.0f / CMaths::Sqrt(normalizedNormal.LengthSq());
	CVector3 up(0.0f, 1.0f, 0.0f);
	up += (normalizedNormal - up) * alignToGround;
	const float32 length = up.Length();
	if (length > 0.0f)
	{
		up *= 1.0f / length;
	}

	return up;
}

void ScatterPlacement::Generate(
	const ScatterPlacementRules_t& rules,
	const IScatterSurface& surface,
	CUtlVector<ScatterInstance_t>& outInstances)
{
	outInstances.RemoveAll();
	int32 nextRow = 0;
	GenerateRows(rules, surface, 0x7FFFFFFF, nextRow, outInstances);
}

bool ScatterPlacement::GenerateRows(
	const ScatterPlacementRules_t& rules,
	const IScatterSurface& surface,
	int32 maxCells,
	int32& nextRow,
	CUtlVector<ScatterInstance_t>& outInstances)
{
	if (!(rules.m_Density > 0.0f) ||
		!(rules.m_Size.m_X > 0.0f) ||
		!(rules.m_Size.m_Z > 0.0f))
	{
		return true;
	}

	const float32 workingDensity = rules.m_Density > 25.0f ? 25.0f : rules.m_Density;
	const float32 cellSize = 1.0f / CMaths::Sqrt(workingDensity);
	const bool useAcceptance = rules.m_Density > workingDensity;
	float32 acceptProbability = 1.0f;
	if (useAcceptance)
	{
		acceptProbability = rules.m_Density / workingDensity;
		if (acceptProbability > 1.0f)
		{
			acceptProbability = 1.0f;
		}
	}
	const float32 halfX = rules.m_Size.m_X * 0.5f;
	const float32 halfZ = rules.m_Size.m_Z * 0.5f;
	const int32 cellCountX = int32(CMaths::Ceil(rules.m_Size.m_X / cellSize));
	const int32 cellCountZ = int32(CMaths::Ceil(rules.m_Size.m_Z / cellSize));
	const int32 gridCellX = int32(floor(rules.m_GridX / float64(cellSize)));
	const int32 gridCellZ = int32(floor(rules.m_GridZ / float64(cellSize)));
	const float32 gridOffsetX = float32(
		rules.m_GridX - float64(gridCellX) * float64(cellSize));
	const float32 gridOffsetZ = float32(
		rules.m_GridZ - float64(gridCellZ) * float64(cellSize));
	const int32 firstCellX = -(cellCountX / 2);
	const int32 firstCellZ = -(cellCountZ / 2);
	const int32 lastCellX =
		firstCellX + cellCountX + (gridOffsetX > 0.0f ? 1 : 0);
	const int32 lastCellZ =
		firstCellZ + cellCountZ + (gridOffsetZ > 0.0f ? 1 : 0);

	float32 minScale = rules.m_MinScale;
	float32 maxScale = rules.m_MaxScale;
	if (maxScale < minScale)
	{
		const float32 swapScale = minScale;
		minScale = maxScale;
		maxScale = swapScale;
	}

	if (minScale < 0.0f)
	{
		minScale = 0.0f;
	}

	if (maxScale < 0.0f)
	{
		maxScale = 0.0f;
	}

	int32 cellCount = 0;
	for (int32 cellZ = firstCellZ + nextRow; cellZ < lastCellZ; cellZ++)
	{
		if (cellCount >= maxCells)
		{
			return false;
		}

		cellCount += lastCellX - firstCellX;
		nextRow++;
		for (int32 cellX = firstCellX; cellX < lastCellX; cellX++)
		{
			const uint32 cellIndex = ScatterCellIndex(
				gridCellX + cellX,
				gridCellZ + cellZ);

			if (useAcceptance)
			{
				const float32 accept = CHash::ToUnitFloat(
					CHash::Mix(rules.m_Seed, cellIndex, 4u));
				if (!(accept < acceptProbability))
				{
					continue;
				}
			}

			const float32 centerX =
				(float32(cellX) + 0.5f) * cellSize - gridOffsetX;
			const float32 centerZ =
				(float32(cellZ) + 0.5f) * cellSize - gridOffsetZ;
			const float32 jitterX = (CHash::ToUnitFloat(
				CHash::Mix(rules.m_Seed, cellIndex, 0u)) - 0.5f) * cellSize;
			const float32 jitterZ = (CHash::ToUnitFloat(
				CHash::Mix(rules.m_Seed, cellIndex, 1u)) - 0.5f) * cellSize;
			const float32 x = centerX + jitterX;
			const float32 z = centerZ + jitterZ;

			if (x < -halfX || x > halfX || z < -halfZ || z > halfZ)
			{
				continue;
			}

			bool isExcluded = false;
			const int32 exclusionCount = rules.m_Exclusions.Count();
			for (int32 i = 0; i + 2 < exclusionCount; i += 3)
			{
				const float32 dx = x - rules.m_Exclusions[i];
				const float32 dz = z - rules.m_Exclusions[i + 1];
				const float32 radius = rules.m_Exclusions[i + 2];
				if (dx * dx + dz * dz < radius * radius)
				{
					isExcluded = true;

					break;
				}
			}

			if (isExcluded)
			{
				continue;
			}

			ScatterSurfaceSample_t sample;
			if (!surface.Sample(x, z, sample))
			{
				continue;
			}

			if (rules.m_MaxSlopeDegrees < 90.0f)
			{
				const float32 normalLengthSq = sample.m_Normal.LengthSq();
				if (!(normalLengthSq > 0.0f))
				{
					continue;
				}

				const float32 upDot = sample.m_Normal.m_Y /
					CMaths::Sqrt(normalLengthSq);
				const float32 minUpDot = CMaths::Cos(
					rules.m_MaxSlopeDegrees * CMaths::Deg2Rad);
				if (upDot < minUpDot)
				{
					continue;
				}
			}

			const float32 scale = minScale +
				(maxScale - minScale) * CHash::ToUnitFloat(
					CHash::Mix(rules.m_Seed, cellIndex, 2u));
			const float32 yaw = rules.m_RandomYaw
				? CHash::ToUnitFloat(
					CHash::Mix(rules.m_Seed, cellIndex, 3u)) * CMaths::TwoPI
				: 0.0f;

			ScatterInstance_t instance(
				CVector3(x, sample.m_Height + rules.m_HeightOffset, z),
				yaw,
				scale);
			instance.m_Up = ComputeUp(sample.m_Normal, rules.m_AlignToGround);
			outInstances.AddToTail(instance);
		}
	}

	return true;
}
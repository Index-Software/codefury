//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCATTER_PLACEMENT_H
#define SCATTER_PLACEMENT_H

#pragma once

#include "mathsfury/Vector3.h"
#include "utils/UtlVector.h"

struct ScatterInstance_t;

struct ScatterSurfaceSample_t
{
	float32 m_Height;
	CVector3 m_Normal;
	float32 m_Weights[4];

	ScatterSurfaceSample_t() :
		m_Height(0.0f),
		m_Normal(0.0f, 1.0f, 0.0f)
	{
		m_Weights[0] = 1.0f;
		m_Weights[1] = 0.0f;
		m_Weights[2] = 0.0f;
		m_Weights[3] = 0.0f;
	}
};

class IScatterSurface
{
public:
	virtual ~IScatterSurface()
	{
	}

	virtual bool Sample(float32 x, float32 z, ScatterSurfaceSample_t& out) const = 0;
};

class CFlatScatterSurface : public IScatterSurface
{
public:
	virtual bool Sample(float32 x, float32 z, ScatterSurfaceSample_t& out) const CF_OVERRIDE
	{
		out = ScatterSurfaceSample_t();

		return true;
	}
};

struct ScatterPlacementRules_t
{
	uint32 m_Seed;
	CVector3 m_Size;
	float64 m_GridX;
	float64 m_GridZ;
	float32 m_Density;
	float32 m_MinScale;
	float32 m_MaxScale;
	bool m_RandomYaw;
	float32 m_MaxSlopeDegrees;
	float32 m_AlignToGround;
	float32 m_HeightOffset;
	CUtlVector<float32> m_Exclusions;

	ScatterPlacementRules_t() :
		m_Seed(0),
		m_Size(0.0f, 0.0f, 0.0f),
		m_GridX(0.0),
		m_GridZ(0.0),
		m_Density(0.0f),
		m_MinScale(1.0f),
		m_MaxScale(1.0f),
		m_RandomYaw(true),
		m_MaxSlopeDegrees(90.0f),
		m_AlignToGround(0.0f),
		m_HeightOffset(0.0f)
	{
	}
};

class ScatterPlacement
{
public:
	static CVector3 ComputeUp(const CVector3& normal, float32 alignToGround);
	static void Generate(
		const ScatterPlacementRules_t& rules,
		const IScatterSurface& surface,
		CUtlVector<ScatterInstance_t>& outInstances);
	static bool GenerateRows(
		const ScatterPlacementRules_t& rules,
		const IScatterSurface& surface,
		int32 maxCells,
		int32& nextRow,
		CUtlVector<ScatterInstance_t>& outInstances);
};

#endif // SCATTER_PLACEMENT_H
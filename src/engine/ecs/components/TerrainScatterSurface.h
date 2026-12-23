//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TERRAIN_SCATTER_SURFACE_H
#define TERRAIN_SCATTER_SURFACE_H

#pragma once

#include "ecs/components/ScatterPlacement.h"
#include "mathsfury/Matrix4.h"
#include "mathsfury/Maths.h"
#include "mathsfury/Vector3d.h"

class CTerrain;

struct TerrainScatterTransform_t
{
	CVector3d m_Origin;
	float32 m_CosYaw;
	float32 m_SinYaw;

	TerrainScatterTransform_t() :
		m_Origin(0.0, 0.0, 0.0),
		m_CosYaw(1.0f),
		m_SinYaw(0.0f)
	{
	}

	TerrainScatterTransform_t(
		const CMatrix4& worldBasis,
		const CVector3d& origin) :
		m_Origin(origin),
		m_CosYaw(1.0f),
		m_SinYaw(0.0f)
	{
		const float32 axisX = worldBasis.m_Data[0];
		const float32 axisZ = worldBasis.m_Data[2];
		const float32 lengthSq = axisX * axisX + axisZ * axisZ;
		if (lengthSq > 0.0f)
		{
			const float32 invLength = 1.0f / CMaths::Sqrt(lengthSq);
			m_CosYaw = axisX * invLength;
			m_SinYaw = axisZ * invLength;
		}
	}

	void ToWorldXZ(
		float32 x,
		float32 z,
		float64& outWorldX,
		float64& outWorldZ) const
	{
		outWorldX = m_Origin.m_X +
			float64(m_CosYaw) * float64(x) -
			float64(m_SinYaw) * float64(z);
		outWorldZ = m_Origin.m_Z +
			float64(m_SinYaw) * float64(x) +
			float64(m_CosYaw) * float64(z);
	}

	void GetGridPosition(float64& outX, float64& outZ) const
	{
		outX = float64(m_CosYaw) * m_Origin.m_X +
			float64(m_SinYaw) * m_Origin.m_Z;
		outZ = float64(m_CosYaw) * m_Origin.m_Z -
			float64(m_SinYaw) * m_Origin.m_X;
	}

	float32 ToLocalY(float64 worldHeight) const
	{
		return float32(worldHeight - m_Origin.m_Y);
	}

	CVector3 ToLocalNormal(const CVector3& normal) const
	{
		return CVector3(
			m_CosYaw * normal.m_X + m_SinYaw * normal.m_Z,
			normal.m_Y,
			-m_SinYaw * normal.m_X + m_CosYaw * normal.m_Z);
	}
};

class CTerrainScatterSurface : public IScatterSurface
{
public:
	CTerrainScatterSurface(
		CTerrain* pTerrain,
		const CMatrix4& worldBasis,
		const CVector3d& worldOrigin);

	virtual bool Sample(
		float32 x,
		float32 z,
		ScatterSurfaceSample_t& out) const CF_OVERRIDE;
	bool SampleNormalExact(float32 x, float32 z, CVector3& outNormal) const;
private:
	CTerrain* m_pTerrain;
	TerrainScatterTransform_t m_Transform;
};

#endif // TERRAIN_SCATTER_SURFACE_H
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ecs/components/TerrainScatterSurface.h"
#include "terrain/CTerrain.h"

CTerrainScatterSurface::CTerrainScatterSurface(
	CTerrain* pTerrain,
	const CMatrix4& worldBasis,
	const CVector3d& worldOrigin) :
	m_pTerrain(pTerrain),
	m_Transform(worldBasis, worldOrigin)
{
}

bool CTerrainScatterSurface::Sample(
	float32 x,
	float32 z,
	ScatterSurfaceSample_t& out) const
{
	if (!m_pTerrain)
	{
		return false;
	}

	float64 worldX = 0.0;
	float64 worldZ = 0.0;
	m_Transform.ToWorldXZ(x, z, worldX, worldZ);

	float64 height = 0.0;
	if (!m_pTerrain->GetHeight(worldX, worldZ, height))
	{
		return false;
	}

	CVector3 normal;
	if (!m_pTerrain->GetNormal(worldX, worldZ, normal))
	{
		return false;
	}

	const float32 length = normal.Length();
	if (length > 0.0f)
	{
		normal *= 1.0f / length;
	}
	else
	{
		normal = CVector3(0.0f, 1.0f, 0.0f);
	}

	out = ScatterSurfaceSample_t();
	out.m_Height = m_Transform.ToLocalY(height);
	out.m_Normal = m_Transform.ToLocalNormal(normal);

	return true;
}

bool CTerrainScatterSurface::SampleNormalExact(
	float32 x,
	float32 z,
	CVector3& outNormal) const
{
	if (!m_pTerrain)
	{
		return false;
	}

	float64 worldX = 0.0;
	float64 worldZ = 0.0;
	m_Transform.ToWorldXZ(x, z, worldX, worldZ);
	if (!m_pTerrain->GetNormalExact(worldX, worldZ, outNormal))
	{
		return false;
	}

	const float32 length = outNormal.Length();
	if (!(length > 0.0f))
	{
		return false;
	}

	outNormal *= 1.0f / length;
	outNormal = m_Transform.ToLocalNormal(outNormal);

	return true;
}
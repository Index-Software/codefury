//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODEL_DATA_H
#define MODEL_DATA_H

#pragma once

#include <float.h>

#include "platform.h"
#include "mathsfury/Vector3.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

static const uint16 s_ModelVersion = 1;
static const uint16 s_ModelStaticStride = 28;

static inline bool IsFinite(float32 value)
{
	return value == value && value <= FLT_MAX && value >= -FLT_MAX;
}

struct ModelVertexLayout_t
{
	enum Enum
	{
		Static = 1,
		StaticTangent = 2
	};
};

struct ModelSubMeshData_t
{
	CVector3 m_Center;
	CVector3 m_Extent;
	uint32 m_FirstIndex;
	uint32 m_IndexCount;
	uint32 m_BaseVertex;
	uint32 m_VertexCount;
	uint16 m_Material;

	ModelSubMeshData_t() :
		m_FirstIndex(0),
		m_IndexCount(0),
		m_BaseVertex(0),
		m_VertexCount(0),
		m_Material(0)
	{
	}
};

struct ModelData_t
{
	CUtlVector<uint8> m_Vertices;
	CUtlVector<uint8> m_Indices;
	CUtlVector<ModelSubMeshData_t> m_SubMeshes;
	CUtlVector<CFixedString> m_Materials;
	CVector3 m_Center;
	CVector3 m_Extent;
	float32 m_Radius;
	uint32 m_Flags;
	uint16 m_VertexLayout;
	uint16 m_VertexStride;
	uint16 m_LodCount;

	ModelData_t() :
		m_Radius(0.0f),
		m_Flags(0),
		m_VertexLayout(ModelVertexLayout_t::Static),
		m_VertexStride(s_ModelStaticStride),
		m_LodCount(1)
	{
	}

	uint32 GetVertexCount() const
	{
		return m_VertexStride > 0
			? uint32(m_Vertices.Count() / m_VertexStride)
			: 0;
	}

	uint32 GetIndexCount() const
	{
		return uint32(m_Indices.Count() / 2);
	}
};

#endif // MODEL_DATA_H
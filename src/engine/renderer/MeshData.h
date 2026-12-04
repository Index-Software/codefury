//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MESH_DATA_H
#define MESH_DATA_H

#pragma once

#include "renderer/Renderer.h"
#include "utils/RefCounted.h"
#include "utils/UtlVector.h"
#include "mathsfury/Vector3.h"

struct SubMesh_t
{
	uint32 m_VertexOffset;
	uint32 m_VertexCount;
	uint32 m_IndexOffset;
	uint32 m_IndexCount;
	uint32 m_MaterialSlot;

	SubMesh_t() :
		m_VertexOffset(0),
		m_VertexCount(0),
		m_IndexOffset(0),
		m_IndexCount(0),
		m_MaterialSlot(0)
	{
	}

	SubMesh_t(
		uint32 vertexOffset,
		uint32 vertexCount,
		uint32 indexOffset,
		uint32 indexCount,
		uint32 materialSlot = 0) :
		m_VertexOffset(vertexOffset),
		m_VertexCount(vertexCount),
		m_IndexOffset(indexOffset),
		m_IndexCount(indexCount),
		m_MaterialSlot(materialSlot)
	{
	}
};

class CMeshData : public CRefCounted
{
public:
	CMeshData();
	CMeshData(const CVertexLayout& layout);
	virtual ~CMeshData() CF_OVERRIDE;

	void SetVertices(const CUtlVector<float32>& verts);
	void SetIndices(const CUtlVector<uint32>& indices);
	void AddSubMesh(
		uint32 vertexOffset,
		uint32 vertexCount,
		uint32 indexOffset,
		uint32 indexCount,
		uint32 materialSlot = 0);

	const CVertexLayout& GetLayout() const
	{
		return m_Layout;
	}

	const CUtlVector<SubMesh_t>& GetSubMeshes() const
	{
		return m_SubMeshes;
	}

	bool HasSubMeshes() const
	{
		return m_SubMeshes.Count() > 0;
	}

	const CVector3& GetAABBCenter() const
	{
		return m_AABBCenter;
	}

	const CVector3& GetAABBExtent() const
	{
		return m_AABBExtent;
	}

	BufferHandle GetVertexBuffer() const
	{
		return m_hVertexBuffer;
	}

	BufferHandle GetIndexBuffer() const
	{
		return m_hIndexBuffer;
	}

	bool Upload(IRenderer& renderer);
	void Draw(IRenderer& renderer) const;
private:
	void CalculateBounds();

	CMeshData(const CMeshData&);
	CMeshData& operator=(const CMeshData&);

	CVertexLayout m_Layout;
	CUtlVector<float32> m_Vertices;
	CUtlVector<uint32> m_Indices;
	CUtlVector<SubMesh_t> m_SubMeshes;
	CVector3 m_AABBCenter;
	CVector3 m_AABBExtent;
	IRenderer* m_pRenderer;
	BufferHandle m_hVertexBuffer;
	BufferHandle m_hIndexBuffer;
};

#endif // MESH_DATA_H
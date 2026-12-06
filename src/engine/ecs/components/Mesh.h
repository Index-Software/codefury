//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MESH_H
#define MESH_H

#pragma once

#include "../EntityComponent.h"
#include "WrenBind.h"
#include "renderer/model/Model.h"
#include "renderer/material/Material.h"
#include "utils/UtlVector.h"
#include "mathsfury/Vector3.h"

class CMesh : public CEntityComponent
{
public:
	CMesh()
	{
	}

	CMesh(const CVertexLayout& layout)
	{
		SetData(CRef<CModel>::Create(layout).Get());
	}

	CMesh(CModel* pData) WREN_CONSTRUCTOR("init new(_)")
	{
		SetData(pData);
	}

	CMesh(const CMesh&);
	CMesh& operator=(const CMesh&);

	virtual const char* TypeName() const CF_OVERRIDE
	{
		return "CMesh";
	}

	void SetData(CModel* pData);

	CModel* GetData() const
	{
		return m_pData.Get();
	}

	void SetVertices(const CUtlVector<float32>& verts);
	void SetIndices(const CUtlVector<uint32>& indices);

	const CVertexLayout& GetLayout() const
	{
		return m_pData.IsValid() ? m_pData->GetLayout() : s_EmptyLayout;
	}

	void AddSubMesh(
		uint32 vertexOffset,
		uint32 vertexCount,
		uint32 indexOffset,
		uint32 indexCount,
		CMaterial* pMaterial = CF_NULL);

	const CUtlVector<SubMesh_t>& GetSubMeshes() const
	{
		return m_pData.IsValid() ? m_pData->GetSubMeshes() : s_EmptySubMeshes;
	}

	bool HasSubMeshes() const
	{
		return m_pData.IsValid() && m_pData->HasSubMeshes();
	}

	void SetMaterial(CMaterial* pMaterial) WREN_BIND("setMaterial(_)");
	void SetMaterial(
		int32 index,
		CMaterial* pMaterial) WREN_BIND("setMaterial(_,_)");
	CMaterial* GetMaterial(int32 index) const;
	int32 GetMaterialCount() const WREN_BIND("getMaterialCount")
	{
		return m_Materials.Count();
	}

	const CUtlVector<CMaterial*>& GetMaterials() const
	{
		return m_Materials.Items();
	}

	bool Upload(IRenderer& renderer);
	void Draw(IRenderer& renderer) const;

	BufferHandle GetVertexBuffer() const
	{
		return m_pData.IsValid() ? m_pData->GetVertexBuffer() : 0;
	}

	BufferHandle GetIndexBuffer() const
	{
		return m_pData.IsValid() ? m_pData->GetIndexBuffer() : 0;
	}

	const CVector3& GetAABBCenter() const WREN_BIND("getAABBCenter")
	{
		return m_pData.IsValid() ? m_pData->GetAABBCenter() : s_ZeroVector;
	}

	const CVector3& GetAABBExtent() const WREN_BIND("getAABBExtent")
	{
		return m_pData.IsValid() ? m_pData->GetAABBExtent() : s_ZeroVector;
	}
private:
	static const CVertexLayout s_EmptyLayout;
	static const CUtlVector<SubMesh_t> s_EmptySubMeshes;
	static const CVector3 s_ZeroVector;

	CRef<CModel> m_pData;
	CRefList<CMaterial> m_Materials;
};

#endif // MESH_H
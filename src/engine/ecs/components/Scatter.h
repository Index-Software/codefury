//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCATTER_H
#define SCATTER_H

#pragma once

#include "../EntityComponent.h"
#include "WrenBind.h"
#include "ecs/components/Mesh.h"
#include "renderer/model/Model.h"
#include "mathsfury/Matrix4.h"
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"
#include "utils/AssetDatabase.h"
#include "utils/UtlVector.h"

class CTransform;

struct ScatterInstance_t
{
	CVector3 m_Position;
	float32 m_Yaw;
	float32 m_Scale;

	ScatterInstance_t() :
		m_Position(0.0f, 0.0f, 0.0f),
		m_Yaw(0.0f),
		m_Scale(1.0f)
	{
	}

	ScatterInstance_t(
		const CVector3& position,
		float32 yaw,
		float32 scale) :
		m_Position(position),
		m_Yaw(yaw),
		m_Scale(scale)
	{
	}
};

struct ScatterChunk_t
{
	CVector3d m_Anchor;
	CVector3 m_Center;
	CVector3 m_Extent;
	uint32 m_First;
	uint32 m_Count;

	ScatterChunk_t() :
		m_Anchor(0.0, 0.0, 0.0),
		m_Center(0.0f, 0.0f, 0.0f),
		m_Extent(0.0f, 0.0f, 0.0f),
		m_First(0),
		m_Count(0)
	{
	}
};

class CScatter : public CEntityComponent
{
public:
	CScatter() :
		m_CachedWorldBasis(1.0f),
		m_CachedWorldPosition(0.0, 0.0, 0.0),
		m_hInstanceBuffer(0),
		m_ChunkSize(16.0f),
		m_pRenderer(CF_NULL),
		m_CastShadows(true),
		m_IsDirty(true),
		m_HasBuilt(false),
		m_HasWarnedInstanceCap(false)
	{
		m_pMesh = CRef<CMesh>::Create();
	}

	CScatter(CModel* pData) WREN_CONSTRUCTOR("init new(_)") :
		m_CachedWorldBasis(1.0f),
		m_CachedWorldPosition(0.0, 0.0, 0.0),
		m_hInstanceBuffer(0),
		m_ChunkSize(16.0f),
		m_pRenderer(CF_NULL),
		m_CastShadows(true),
		m_IsDirty(true),
		m_HasBuilt(false),
		m_HasWarnedInstanceCap(false)
	{
		m_pMesh = CRef<CMesh>::Create();
		if (m_pMesh.IsValid() && pData)
		{
			m_pMesh->SetData(pData);
		}
	}

	virtual ~CScatter() CF_OVERRIDE;

	CScatter(const CScatter& other);
	CScatter& operator=(const CScatter& other);

	static void RegisterSchema();

	virtual const char* TypeName() const CF_OVERRIDE
	{
		return "CScatter";
	}

	virtual bool OnSceneLoaded() CF_OVERRIDE;

	void SetMaterial(CMaterial* pMaterial) WREN_BIND("setMaterial(_)")
	{
		if (m_pMesh.IsValid())
		{
			m_pMesh->SetMaterial(pMaterial);
		}
	}

	void SetMaterial(
		int32 index,
		CMaterial* pMaterial) WREN_BIND("setMaterial(_,_)")
	{
		if (m_pMesh.IsValid())
		{
			m_pMesh->SetMaterial(index, pMaterial);
		}
	}

	void AddInstance(
		const CVector3& position,
		float32 yaw,
		float32 scale) WREN_BIND("addInstance(_,_,_)");
	void ClearInstances() WREN_BIND("clearInstances()");

	int32 GetInstanceCount() const WREN_BIND("getInstanceCount")
	{
		return m_Instances.Count();
	}

	int32 GetChunkCount() const WREN_BIND("getChunkCount")
	{
		return m_Chunks.Count();
	}

	void SetChunkSize(float32 chunkSize) WREN_BIND("setChunkSize(_)")
	{
		if (chunkSize <= 0.0f)
		{
			return;
		}

		m_ChunkSize = chunkSize;
		m_IsDirty = true;
	}

	float32 GetChunkSize() const WREN_BIND("getChunkSize")
	{
		return m_ChunkSize;
	}

	void SetCastShadows(bool castShadows) WREN_BIND("setCastShadows(_)")
	{
		m_CastShadows = castShadows;
	}

	bool GetCastShadows() const WREN_BIND("getCastShadows")
	{
		return m_CastShadows;
	}

	CMesh* GetMesh() const
	{
		return m_pMesh.Get();
	}

	const ScatterChunk_t* GetChunk(int32 index) const
	{
		return index >= 0 && index < m_Chunks.Count()
			? &m_Chunks[index]
			: CF_NULL;
	}

	const CUtlVector<ScatterChunk_t>& GetChunks() const
	{
		return m_Chunks;
	}

	BufferHandle GetInstanceBuffer() const
	{
		return m_hInstanceBuffer;
	}

	void EnsureBuilt(IRenderer& renderer, const CTransform* pTransform);
private:
	void Rebuild(
		IRenderer& renderer,
		const CMatrix4& worldBasis,
		const CVector3d& worldPosition);
	void ReleaseInstanceBuffer();

	CMatrix4 m_CachedWorldBasis;
	CVector3d m_CachedWorldPosition;
	AssetGUID_t m_ModelGUID;
	CUtlVector<AssetGUID_t> m_MaterialGUIDs;
	CUtlVector<ScatterInstance_t> m_Instances;
	CUtlVector<ScatterChunk_t> m_Chunks;
	CRef<CMesh> m_pMesh;
	BufferHandle m_hInstanceBuffer;
	float32 m_ChunkSize;
	IRenderer* m_pRenderer;
	bool m_CastShadows;
	bool m_IsDirty;
	bool m_HasBuilt;
	bool m_HasWarnedInstanceCap;
};

#endif // SCATTER_H
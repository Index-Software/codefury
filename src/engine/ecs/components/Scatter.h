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
#include "ecs/components/ScatterPlacement.h"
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
	CVector3 m_Up;
	float32 m_Yaw;
	float32 m_Scale;

	ScatterInstance_t() :
		m_Position(0.0f, 0.0f, 0.0f),
		m_Up(0.0f, 1.0f, 0.0f),
		m_Yaw(0.0f),
		m_Scale(1.0f)
	{
	}

	ScatterInstance_t(
		const CVector3& position,
		float32 yaw,
		float32 scale) :
		m_Position(position),
		m_Up(0.0f, 1.0f, 0.0f),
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
	float32 m_MaxScale;
	int32 m_CurrentLod;

	ScatterChunk_t() :
		m_Anchor(0.0, 0.0, 0.0),
		m_Center(0.0f, 0.0f, 0.0f),
		m_Extent(0.0f, 0.0f, 0.0f),
		m_First(0),
		m_Count(0),
		m_MaxScale(1.0f),
		m_CurrentLod(-1)
	{
	}
};

struct ScatterCellEntry_t
{
	uint64 m_Key;
	int32 m_Chunk;
};

struct ScatterCellMap_t
{
	CUtlVector<ScatterCellEntry_t> m_Entries;
	int32 m_Count;
	int32 m_Mask;

	void Init(int32 capacity)
	{
		m_Entries.SetCount(capacity);
		for (int32 i = 0; i < capacity; i++)
		{
			m_Entries[i].m_Key = 0;
			m_Entries[i].m_Chunk = -1;
		}

		m_Count = 0;
		m_Mask = capacity - 1;
	}

	int32 Find(uint64 key) const
	{
		const uint64 mixed = key * 0x9E3779B97F4A7C15ull;
		int32 slot = int32((mixed >> 32) & uint64(m_Mask));
		for (int32 i = 0; i < m_Entries.Count(); i++)
		{
			const ScatterCellEntry_t& entry = m_Entries[slot];
			if (entry.m_Chunk == -1)
				return -1;

			if (entry.m_Key == key)
				return entry.m_Chunk;

			slot = (slot + 1) & m_Mask;
		}

		return -1;
	}

	void Insert(uint64 key, int32 chunkIndex)
	{
		const uint64 mixed = key * 0x9E3779B97F4A7C15ull;
		int32 slot = int32((mixed >> 32) & uint64(m_Mask));
		for (int32 i = 0; i < m_Entries.Count(); i++)
		{
			ScatterCellEntry_t& entry = m_Entries[slot];
			if (entry.m_Chunk == -1)
			{
				entry.m_Key = key;
				entry.m_Chunk = chunkIndex;
				m_Count++;

				if ((m_Count + 1) * 10 > m_Entries.Count() * 7)
					Rehash(m_Entries.Count() * 2);

				return;
			}

			if (entry.m_Key == key)
				return;

			slot = (slot + 1) & m_Mask;
		}
	}

	void Rehash(int32 newCapacity)
	{
		const CUtlVector<ScatterCellEntry_t> oldEntries = m_Entries;
		Init(newCapacity);
		for (int32 i = 0; i < oldEntries.Count(); i++)
		{
			if (oldEntries[i].m_Chunk != -1)
				Insert(oldEntries[i].m_Key, oldEntries[i].m_Chunk);
		}
	}
};

struct ScatterGenerationState_t
{
	ScatterPlacementRules_t m_Rules;
	CMatrix4 m_WorldBasis;
	CVector3d m_WorldPosition;
	CUtlVector<ScatterInstance_t> m_PlacedInstances;
	CUtlVector<int32> m_ChunkCellXs;
	CUtlVector<int32> m_ChunkCellZs;
	CUtlVector<CUtlVector<int32> > m_ChunkInstanceIndices;
	CUtlVector<ScatterChunk_t> m_Chunks;
	CUtlVector<float32> m_InstanceRows;
	int32 m_NextCellRow;
	int32 m_NextChunk;
	bool m_IsActive;
	bool m_IsPlaced;

	ScatterGenerationState_t() :
		m_WorldBasis(1.0f),
		m_WorldPosition(0.0, 0.0, 0.0),
		m_NextCellRow(0),
		m_NextChunk(0),
		m_IsActive(false),
		m_IsPlaced(false)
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
		m_DrawDistance(0.0f),
		m_LodBias(1.0f),
		m_pRenderer(CF_NULL),
		m_CastShadows(true),
		m_Seed(0),
		m_Size(0.0f, 0.0f, 0.0f),
		m_Density(0.0f),
		m_MinScale(1.0f),
		m_MaxScale(1.0f),
		m_RandomYaw(true),
		m_MaxSlopeDegrees(90.0f),
		m_AlignToGround(0.0f),
		m_HeightOffset(0.0f),
		m_InstanceCount(0),
		m_MaxInstances(0),
		m_IsDirty(true),
		m_HasBuilt(false)
	{
		m_pMesh = CRef<CMesh>::Create();
	}

	CScatter(CModel* pData) WREN_CONSTRUCTOR("init new(_)") :
		m_CachedWorldBasis(1.0f),
		m_CachedWorldPosition(0.0, 0.0, 0.0),
		m_hInstanceBuffer(0),
		m_ChunkSize(16.0f),
		m_DrawDistance(0.0f),
		m_LodBias(1.0f),
		m_pRenderer(CF_NULL),
		m_CastShadows(true),
		m_Seed(0),
		m_Size(0.0f, 0.0f, 0.0f),
		m_Density(0.0f),
		m_MinScale(1.0f),
		m_MaxScale(1.0f),
		m_RandomYaw(true),
		m_MaxSlopeDegrees(90.0f),
		m_AlignToGround(0.0f),
		m_HeightOffset(0.0f),
		m_InstanceCount(0),
		m_MaxInstances(0),
		m_IsDirty(true),
		m_HasBuilt(false)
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
	bool LoadInstanceData(const char* pPath) WREN_BIND("loadInstanceData(_)");

	void SetSeed(int32 seed) WREN_BIND("setSeed(_)")
	{
		m_Seed = seed;
		m_IsDirty = true;
	}

	int32 GetSeed() const WREN_BIND("getSeed")
	{
		return m_Seed;
	}

	void SetDensity(float32 density) WREN_BIND("setDensity(_)")
	{
		m_Density = density;
		m_IsDirty = true;
	}

	float32 GetDensity() const WREN_BIND("getDensity")
	{
		return m_Density;
	}

	void SetSize(const CVector3& size) WREN_BIND("setSize(_)")
	{
		m_Size = size;
		m_IsDirty = true;
	}

	CVector3 GetSize() const WREN_BIND("getSize")
	{
		return m_Size;
	}

	void SetMinScale(float32 minScale) WREN_BIND("setMinScale(_)")
	{
		m_MinScale = minScale;
		m_IsDirty = true;
	}

	float32 GetMinScale() const WREN_BIND("getMinScale")
	{
		return m_MinScale;
	}

	void SetMaxScale(float32 maxScale) WREN_BIND("setMaxScale(_)")
	{
		m_MaxScale = maxScale;
		m_IsDirty = true;
	}

	float32 GetMaxScale() const WREN_BIND("getMaxScale")
	{
		return m_MaxScale;
	}

	void SetRandomYaw(bool randomYaw) WREN_BIND("setRandomYaw(_)")
	{
		m_RandomYaw = randomYaw;
		m_IsDirty = true;
	}

	bool GetRandomYaw() const WREN_BIND("getRandomYaw")
	{
		return m_RandomYaw;
	}

	void SetMaxSlopeDegrees(float32 maxSlopeDegrees) WREN_BIND("setMaxSlopeDegrees(_)")
	{
		m_MaxSlopeDegrees = maxSlopeDegrees;
		m_IsDirty = true;
	}

	float32 GetMaxSlopeDegrees() const WREN_BIND("getMaxSlopeDegrees")
	{
		return m_MaxSlopeDegrees;
	}

	void SetAlignToGround(float32 alignToGround) WREN_BIND("setAlignToGround(_)")
	{
		m_AlignToGround = alignToGround < 0.0f ? 0.0f :
			(alignToGround > 1.0f ? 1.0f : alignToGround);
		m_IsDirty = true;
	}

	float32 GetAlignToGround() const WREN_BIND("getAlignToGround")
	{
		return m_AlignToGround;
	}

	void SetHeightOffset(float32 heightOffset) WREN_BIND("setHeightOffset(_)")
	{
		m_HeightOffset = heightOffset;
		m_IsDirty = true;
	}

	float32 GetHeightOffset() const WREN_BIND("getHeightOffset")
	{
		return m_HeightOffset;
	}

	void AddExclusion(float32 x, float32 z, float32 radius)
		WREN_BIND("addExclusion(_,_,_)")
	{
		m_Exclusions.AddToTail(x);
		m_Exclusions.AddToTail(z);
		m_Exclusions.AddToTail(radius);
		m_IsDirty = true;
	}

	void ClearExclusions() WREN_BIND("clearExclusions()")
	{
		m_Exclusions.RemoveAll();
		m_IsDirty = true;
	}

	int32 GetInstanceCount() const WREN_BIND("getInstanceCount")
	{
		return m_InstanceCount;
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

	void SetMaxInstances(int32 maxInstances) WREN_BIND("setMaxInstances(_)")
	{
		if (maxInstances < 0)
		{
			return;
		}

		m_MaxInstances = maxInstances;
		m_IsDirty = true;
	}

	int32 GetMaxInstances() const WREN_BIND("getMaxInstances")
	{
		return m_MaxInstances;
	}

	void SetDrawDistance(float32 drawDistance) WREN_BIND("setDrawDistance(_)")
	{
		if (drawDistance < 0.0f)
		{
			return;
		}

		m_DrawDistance = drawDistance;
	}

	float32 GetDrawDistance() const WREN_BIND("getDrawDistance")
	{
		return m_DrawDistance;
	}

	void SetLodBias(float32 lodBias) WREN_BIND("setLodBias(_)")
	{
		if (lodBias <= 0.0f)
		{
			return;
		}

		m_LodBias = lodBias;
	}

	float32 GetLodBias() const WREN_BIND("getLodBias")
	{
		return m_LodBias;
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

	const CVector3d& GetWorldPosition() const
	{
		return m_CachedWorldPosition;
	}

	const ScatterChunk_t* GetChunk(int32 index) const
	{
		return index >= 0 && index < m_Chunks.Count()
			? &m_Chunks[index]
			: CF_NULL;
	}

	int32 GetChunkLod(int32 chunkIndex) const;
	int32 SelectChunkLod(int32 chunkIndex, float32 screenSize);

	const CUtlVector<ScatterChunk_t>& GetChunks() const
	{
		return m_Chunks;
	}

	BufferHandle GetInstanceBuffer() const
	{
		return m_hInstanceBuffer;
	}

	static const CVertexLayout& GetInstanceLayout();

	void Update(
		IRenderer& renderer,
		const CTransform* pTransform,
		float64 deadline);
private:
	int32 GetEffectiveMaxInstances() const;
	void ReleaseInstanceBuffer();
	bool PlaceInstances(const CMesh* pMesh, float64 deadline);
	bool BuildChunks(const CMesh* pMesh, float64 deadline);

	CMatrix4 m_CachedWorldBasis;
	CVector3d m_CachedWorldPosition;
	AssetGUID_t m_ModelGUID;
	AssetGUID_t m_InstanceDataGUID;
	CUtlVector<AssetGUID_t> m_MaterialGUIDs;
	CUtlVector<ScatterInstance_t> m_Instances;
	CUtlVector<ScatterChunk_t> m_Chunks;
	CRef<CMesh> m_pMesh;
	BufferHandle m_hInstanceBuffer;
	float32 m_ChunkSize;
	float32 m_DrawDistance;
	float32 m_LodBias;
	IRenderer* m_pRenderer;
	bool m_CastShadows;
	int32 m_Seed;
	CVector3 m_Size;
	float32 m_Density;
	float32 m_MinScale;
	float32 m_MaxScale;
	bool m_RandomYaw;
	float32 m_MaxSlopeDegrees;
	float32 m_AlignToGround;
	float32 m_HeightOffset;
	CUtlVector<float32> m_Exclusions;
	int32 m_InstanceCount;
	int32 m_MaxInstances;
	ScatterGenerationState_t m_Generation;
	bool m_IsDirty;
	bool m_HasBuilt;
};

#endif // SCATTER_H
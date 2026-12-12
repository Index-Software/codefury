//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CTERRAIN_DATA_H
#define CTERRAIN_DATA_H

#pragma once

#include "platform.h"
#include "renderer/Renderable.h"
#include "renderer/Renderer.h"
#include "terrain/TerrainData.h"
#include "terrain/TerrainGeometry.h"
#include "utils/AsyncLoadQueue.h"
#include "utils/Color.h"
#include "utils/FixedString.h"
#include "utils/RefCounted.h"
#include "utils/UtlVector.h"
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"

class CMaterial;
class CTerrainNodeRenderable;

struct TerrainRuntimeNode_t
{
	TerrainNodeInfo_t m_Info;
	TerrainNodeRecord_t m_Record;
	int32 m_SourceIndex;
	bool m_IsPending;
	bool m_IsFailed;

	TerrainRuntimeNode_t() :
		m_SourceIndex(-1),
		m_IsPending(false),
		m_IsFailed(false)
	{
	}
};

struct TerrainNodeLoadJob_t
{
	CUtlVector<TerrainVertex_t> m_Vertices;
	CFixedString m_Path;
	float32 m_MinH;
	float32 m_MaxH;
	float32 m_Spacing;
	uint32 m_Generation;
	uint32 m_Level;
	uint32 m_Offset;
	uint32 m_Size;
	int32 m_NodeIndex;
	bool m_IsLoaded;

	TerrainNodeLoadJob_t() :
		m_MinH(0.0f),
		m_MaxH(0.0f),
		m_Spacing(0.0f),
		m_Generation(0),
		m_Level(0),
		m_Offset(0),
		m_Size(0),
		m_NodeIndex(-1),
		m_IsLoaded(false)
	{
	}
};

bool TerrainNodeIsResident(int32 nodeIndex, void* pContext);

class CTerrainData : public CRefCounted
{
public:
	explicit CTerrainData(IRenderer* pRenderer);
	virtual ~CTerrainData() CF_OVERRIDE;

	static CRef<CTerrainData> LoadFromFile(
		IRenderer* pRenderer,
		const char* pPath);

	const CUtlVector<TerrainRuntimeNode_t>& GetNodes() const
	{
		return m_Nodes;
	}

	const CVertexLayout& GetVertexLayout() const
	{
		return m_Layout;
	}

	BufferHandle GetIndexBuffer() const
	{
		return m_hIndexBuffer;
	}

	CMaterial* GetLevelMaterial(uint32 level) const;
	uint32 GetLevelCount() const
	{
		return m_LevelCount;
	}

	float64 GetSampleSpacing() const
	{
		return m_SampleSpacing;
	}

	const CUtlVector<TerrainSelection_t>& Select(
		const CVector3d& cameraPosition,
		const CVector3d& terrainOrigin,
		const Plane_t* pFrustumPlanes,
		const CColor& color);
	void BeginRenderables();
	CTerrainNodeRenderable* AcquireRenderable(
		const TerrainSelection_t& selection,
		const CVector3d& terrainOrigin);
	void PrintStats() const;
private:
	bool Load(const char* pPath);
	bool AddNodeRecords(
		const CUtlVector<TerrainNodeRecord_t>& records,
		int32 sourceIndex);
	bool CreatePool(uint32 poolSize);
	bool LoadPinnedNodes(
		const CUtlVector<uint8>& worldPayload,
		uint32 worldPayloadStart);
	int32 FindFreeSlot() const;
	int32 AssignSlot(int32 nodeIndex);
	bool UploadNode(
		int32 nodeIndex,
		const CUtlVector<TerrainVertex_t>& vertices,
		bool shouldEvict);
	void ProcessCompletions();
	void PushRequests();
	bool CreateLevelMaterials();
	void RefreshLevelMaterials(
		float64 baseRange,
		bool showLod,
		const CColor& color);
	void ReleaseBuffers();
	void StopLoadQueue();

	friend class CTerrainNodeRenderable;
	friend bool TerrainNodeIsResident(int32 nodeIndex, void* pContext);

	CUtlVector<TerrainRuntimeNode_t> m_Nodes;
	CUtlVector<TerrainNodeInfo_t> m_NodeInfos;
	CUtlVector<int32> m_NodeGrid;
	CUtlVector<uint32> m_LevelOffsets;
	CUtlVector<CFixedString> m_SourcePaths;
	CUtlVector<CFixedString> m_WarnedFailedFiles;
	CUtlVector<int32> m_NodeSlotIndices;
	CUtlVector<uint32> m_NodeLastUsedFrames;
	CUtlVector<uint8> m_NodePinFlags;
	CUtlVector<int32> m_SlotOwners;
	CUtlVector<TerrainSelection_t> m_Selections;
	CUtlVector<TerrainRequest_t> m_Requests;
	CUtlVector<CTerrainNodeRenderable*> m_Renderables;
	CAsyncLoadQueue<TerrainNodeLoadJob_t> m_LoadQueue;
	CRefList<CMaterial> m_Materials;
	CUtlVector<float32> m_MorphStarts;
	CUtlVector<float32> m_MorphEnds;
	CVertexLayout m_Layout;
	IRenderer* m_pRenderer;
	CColor m_LastColor;
	float64 m_SampleSpacing;
	BufferHandle m_hIndexBuffer;
	BufferHandle m_hPoolBuffer;
	uint32 m_LevelCount;
	uint32 m_NodesPerSide;
	uint32 m_Generation;
	uint32 m_FrameCounter;
	uint32 m_LoadsCompleted;
	uint32 m_Evictions;
	uint32 m_PoolSize;
	uint32 m_MinLevel;
	uint64 m_MetadataBytes;
	int32 m_RenderableCursor;
	bool m_HasRefreshedMaterials;
	bool m_LastShowLod;
	bool m_HasWarnedLodRangeClamp;
};

class CTerrainNodeRenderable : public IRenderable
{
public:
	CTerrainNodeRenderable();
	virtual ~CTerrainNodeRenderable() CF_OVERRIDE;

	virtual CMatrix4 GetRelativeModelMatrix(
		const CVector3d& origin) const CF_OVERRIDE;
	virtual void GetLocalBounds(
		CVector3& outCenter,
		CVector3& outExtent) const CF_OVERRIDE;
	virtual CMaterial* GetMaterial() const CF_OVERRIDE;
	virtual bool IsShadowCaster() const CF_OVERRIDE;
	virtual bool IsPointShadowCaster() const CF_OVERRIDE;
	virtual void Draw(IRenderer& renderer) const CF_OVERRIDE;
private:
	friend class CTerrainData;

	CTerrainData* m_pData;
	CVector3d m_TerrainOrigin;
	int32 m_NodeIndex;
	uint32 m_QuadrantMask;
};

#endif // CTERRAIN_DATA_H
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
class CTexture;
class CTerrainNodeRenderable;

struct TerrainRuntimeNode_t
{
	TerrainNodeInfo_t m_Info;
	TerrainNodeRecord_t m_Record;
	int32 m_SourceIndex;
	bool m_IsPending;
	bool m_IsFailed;
	bool m_IsWeightsPending;
	bool m_IsBaseColorPending;
	bool m_IsWeightsFailed;
	bool m_IsBaseColorFailed;

	TerrainRuntimeNode_t() :
		m_SourceIndex(-1),
		m_IsPending(false),
		m_IsFailed(false),
		m_IsWeightsPending(false),
		m_IsBaseColorPending(false),
		m_IsWeightsFailed(false),
		m_IsBaseColorFailed(false)
	{
	}
};

struct TerrainNodeLoadJob_t
{
	CUtlVector<TerrainVertex_t> m_Vertices;
	CUtlVector<uint16> m_CpuHeights;
	CUtlVector<uint8> m_WeightsPayload;
	CUtlVector<uint8> m_BaseColorPayload;
	CFixedString m_Path;
	float32 m_MinH;
	float32 m_MaxH;
	float32 m_Spacing;
	uint32 m_Generation;
	uint32 m_Level;
	uint32 m_Offset;
	uint32 m_Size;
	uint32 m_WeightsOffset;
	uint32 m_WeightsSize;
	uint32 m_BaseColorOffset;
	uint32 m_BaseColorSize;
	uint32 m_ExpectedWeightsSize;
	uint32 m_ExpectedBaseColorSize;
	int32 m_NodeIndex;
	bool m_IsLoaded;
	bool m_LoadVertices;
	bool m_LoadWeights;
	bool m_LoadBaseColor;
	bool m_AreVerticesLoaded;
	bool m_AreWeightsLoaded;
	bool m_AreBaseColorLoaded;

	TerrainNodeLoadJob_t() :
		m_MinH(0.0f),
		m_MaxH(0.0f),
		m_Spacing(0.0f),
		m_Generation(0),
		m_Level(0),
		m_Offset(0),
		m_Size(0),
		m_WeightsOffset(0),
		m_WeightsSize(0),
		m_BaseColorOffset(0),
		m_BaseColorSize(0),
		m_ExpectedWeightsSize(0),
		m_ExpectedBaseColorSize(0),
		m_NodeIndex(-1),
		m_IsLoaded(false),
		m_LoadVertices(false),
		m_LoadWeights(false),
		m_LoadBaseColor(false),
		m_AreVerticesLoaded(false),
		m_AreWeightsLoaded(false),
		m_AreBaseColorLoaded(false)
	{
	}
};

struct TerrainTextureRequestKind_t
{
	enum Enum
	{
		Weights,
		BaseColor
	};
};

struct TerrainTextureRequest_t
{
	int32 m_NodeIndex;
	uint32 m_Level;
	uint32 m_Kind;
	float32 m_DistanceSq;

	TerrainTextureRequest_t() :
		m_NodeIndex(-1),
		m_Level(0),
		m_Kind(uint32(TerrainTextureRequestKind_t::Weights)),
		m_DistanceSq(0.0f)
	{
	}

	TerrainTextureRequest_t(
		int32 nodeIndex,
		uint32 level,
		uint32 kind,
		float32 distanceSq) :
		m_NodeIndex(nodeIndex),
		m_Level(level),
		m_Kind(kind),
		m_DistanceSq(distanceSq)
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
	CMaterial* GetNearLevelMaterial(uint32 level) const;
	bool GetHeight(float64 worldX, float64 worldZ, float64& outHeight) const;
	bool GetNormal(float64 worldX, float64 worldZ, CVector3& outNormal) const;
	bool GetHeightExact(float64 worldX, float64 worldZ, float64& outHeight);
	bool GetNormalExact(float64 worldX, float64 worldZ, CVector3& outNormal);

	void SetTerrainOrigin(const CVector3d& origin)
	{
		m_TerrainOrigin = origin;
	}

	const CVector3d& GetTerrainOrigin() const
	{
		return m_TerrainOrigin;
	}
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
	bool CreateTexturePools();
	bool CreatePoolTextures(
		uint32 poolSize,
		TextureFormat_t::Enum format,
		uint32 textureSize,
		uint32 mipCount,
		CUtlVector<TextureHandle>& outTextures);
	void DestroyPoolTextures(CUtlVector<TextureHandle>& textures);
	bool CreateTerrainNodeBuffer();
	void ResolvePaletteMaterials();
	bool LoadPinnedNodes(
		const CUtlVector<uint8>& worldPayload,
		uint32 worldPayloadStart);
	bool LoadPinnedBaseColorTiles(
		const CUtlVector<uint8>& worldPayload,
		uint32 worldPayloadStart);
	int32 GetBaseColorTileNode(int32 nodeIndex) const;
	int32 FindResidentBaseColorTile(int32 nodeIndex) const;
	int32 FindFreeWeightsSlot() const;
	int32 AssignWeightsSlot(int32 nodeIndex);
	int32 FindFreeBaseColorSlot() const;
	int32 AssignBaseColorSlot(int32 nodeIndex);
	bool UploadPoolTexture(
		TextureHandle hTexture,
		const CUtlVector<uint8>& payload,
		TextureFormat_t::Enum format,
		uint32 textureSize,
		uint32 mipCount);
	bool UploadWeights(
		int32 nodeIndex,
		const CUtlVector<uint8>& payload,
		bool shouldEvict);
	bool UploadBaseColor(
		int32 nodeIndex,
		const CUtlVector<uint8>& payload,
		bool shouldEvict);
	int32 FindFreeSlot() const;
	int32 AssignSlot(int32 nodeIndex);
	bool UploadNode(
		int32 nodeIndex,
		const CUtlVector<TerrainVertex_t>& vertices,
		const CUtlVector<uint16>& cpuHeights,
		bool shouldEvict);
	void ClearSlotHeights(int32 slot);
	bool GetResidentQueryBlock(
		float64 localX,
		float64 localZ,
		const uint16*& outHeights,
		int32& outNodeIndex,
		float64& outGridX,
		float64& outGridZ) const;
	bool GetExactQueryBlock(
		float64 localX,
		float64 localZ,
		const uint16*& outHeights,
		int32& outNodeIndex,
		float64& outGridX,
		float64& outGridZ,
		CUtlVector<uint16>& outScratch);
	bool AcquireExactHeights(
		int32 nodeIndex,
		const uint16*& outHeights,
		CUtlVector<uint16>& outScratch);
	int32 FindHeightCacheEntry(int32 nodeIndex) const;
	int32 GetHeightCacheVictim() const;
	void TouchHeightCacheEntry(int32 entryIndex);
	void ProcessCompletions();
	void WarnLoadFailed(const CFixedString& path);
	void ProcessJob(TerrainNodeLoadJob_t* pJob);
	uint32 GetJobUploadCost(const TerrainNodeLoadJob_t* pJob) const;
	void PushRequests();
	void PushTextureRequests();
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
	CUtlVector<uint16> m_CpuHeights;
	CUtlVector<int32> m_HeightCacheNodeIndices;
	CUtlVector<uint32> m_HeightCacheLastUsed;
	CUtlVector<uint16> m_HeightCacheHeights;
	CUtlVector<TerrainSelection_t> m_Selections;
	CUtlVector<TerrainRequest_t> m_Requests;
	CUtlVector<CTerrainNodeRenderable*> m_Renderables;
	CAsyncLoadQueue<TerrainNodeLoadJob_t> m_LoadQueue;
	CUtlVector<TerrainNodeLoadJob_t*> m_DeferredJobs;
	CUtlVector<TerrainTextureRequest_t> m_TextureRequests;
	CUtlVector<TerrainPaletteEntry_t> m_Palette;
	CUtlVector<CTexture*> m_PaletteTextures;
	CUtlVector<CTexture*> m_PaletteNormalTextures;
	CRefList<CTexture> m_PaletteNormalRefs;
	CUtlVector<int32> m_NodeWeightsSlots;
	CUtlVector<int32> m_NodeBaseColorSlots;
	CUtlVector<uint32> m_NodeWeightsLastUsed;
	CUtlVector<uint32> m_NodeBaseColorLastUsed;
	CUtlVector<uint8> m_NodeWeightsPinFlags;
	CUtlVector<int32> m_WeightsSlotOwners;
	CUtlVector<int32> m_BaseColorSlotOwners;
	CUtlVector<TextureHandle> m_WeightsPoolTextures;
	CUtlVector<TextureHandle> m_BaseColorPoolTextures;
	CRefList<CMaterial> m_PaletteMaterials;
	CRefList<CMaterial> m_Materials;
	CRefList<CMaterial> m_NearMaterials;
	CUtlVector<float32> m_MorphStarts;
	CUtlVector<float32> m_MorphEnds;
	CUtlVector<float32> m_NearMorphStarts;
	CUtlVector<float32> m_NearMorphEnds;
	CVertexLayout m_Layout;
	IRenderer* m_pRenderer;
	CColor m_LastColor;
	CVector3d m_TerrainOrigin;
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
	uint32 m_HeightCacheCapacity;
	uint32 m_HeightCacheTick;
	uint64 m_MetadataBytes;
	int32 m_RenderableCursor;
	bool m_HasRefreshedMaterials;
	bool m_LastShowLod;
	bool m_HasWarnedLodRangeClamp;
	TextureHandle m_hWhiteTexture;
	TextureHandle m_hFlatNormalTexture;
	BufferHandle m_hTerrainNodeBuffer;
	UniformBlockLayoutHandle m_hTerrainNodeLayout;
	uint32 m_MaterialLevels;
	uint32 m_BaseColorMinLevel;
	uint32 m_WeightsTextureSize;
	uint32 m_BaseColorTextureSize;
	uint32 m_WeightsPoolSize;
	uint32 m_BaseColorPoolSize;
	uint32 m_WeightsLoads;
	uint32 m_BaseColorLoads;
	uint32 m_WeightsEvictions;
	uint32 m_BaseColorEvictions;
	float32 m_DetailFadeStart;
	float32 m_DetailFadeEnd;
	uint8 m_DetailBlendMode;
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
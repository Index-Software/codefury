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
	BufferHandle m_hVertexBuffer;

	TerrainRuntimeNode_t() :
		m_hVertexBuffer(0)
	{
	}
};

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
private:
	bool Load(const char* pPath);
	bool AddNodes(
		const CUtlVector<TerrainNodeRecord_t>& records,
		const CUtlVector<uint8>& payload,
		uint32 payloadStart,
		const char* pSourcePath);
	bool CreateLevelMaterials();
	void RefreshLevelMaterials(
		float64 baseRange,
		bool showLod,
		const CColor& color);
	void ReleaseBuffers();

	friend class CTerrainNodeRenderable;

	CUtlVector<TerrainRuntimeNode_t> m_Nodes;
	CUtlVector<TerrainNodeInfo_t> m_NodeInfos;
	CUtlVector<CFixedString> m_NodeSourcePaths;
	CUtlVector<int32> m_NodeGrid;
	CUtlVector<uint32> m_LevelOffsets;
	CUtlVector<TerrainSelection_t> m_Selections;
	CUtlVector<CTerrainNodeRenderable*> m_Renderables;
	CRefList<CMaterial> m_Materials;
	CUtlVector<float32> m_MorphStarts;
	CUtlVector<float32> m_MorphEnds;
	CUtlVector<float32> m_HeightsScratch;
	CVertexLayout m_Layout;
	IRenderer* m_pRenderer;
	CColor m_LastColor;
	float64 m_SampleSpacing;
	BufferHandle m_hIndexBuffer;
	uint32 m_LevelCount;
	uint32 m_NodesPerSide;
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
	virtual void Draw(IRenderer& renderer) const CF_OVERRIDE;
private:
	friend class CTerrainData;

	CTerrainData* m_pData;
	CVector3d m_TerrainOrigin;
	int32 m_NodeIndex;
	uint32 m_QuadrantMask;
};

#endif // CTERRAIN_DATA_H
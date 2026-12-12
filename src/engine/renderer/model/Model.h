//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODEL_H
#define MODEL_H

#pragma once

#include "renderer/AssetLoadState.h"
#include "renderer/Renderer.h"
#include "utils/FixedString.h"
#include "utils/RefCounted.h"
#include "utils/UtlVector.h"
#include "WrenBind.h"
#include "mathsfury/Vector3.h"

struct ModelData_t;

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

struct ModelLod_t
{
	uint32 m_FirstSubMesh;
	uint32 m_SubMeshCount;
	float32 m_ScreenSize;

	ModelLod_t() :
		m_FirstSubMesh(0),
		m_SubMeshCount(0),
		m_ScreenSize(0.0f)
	{
	}
};

class CModel : public CRefCounted
{
public:
	CModel();
	CModel(const CVertexLayout& layout);
	virtual ~CModel() CF_OVERRIDE;

	static CRef<CModel> LoadFromFile(IRenderer* pRenderer, const char* pPath)
		WREN_BIND_STATIC("loadFromFile(_)");
	static CRef<CModel> LoadFromFileAsync(IRenderer* pRenderer, const char* pPath)
		WREN_BIND_STATIC("loadAsync(_)");

	void SetVertices(const CUtlVector<float32>& verts);
	void SetIndices(const CUtlVector<uint32>& indices);
	void AddSubMesh(
		uint32 vertexOffset,
		uint32 vertexCount,
		uint32 indexOffset,
		uint32 indexCount,
		uint32 materialSlot = 0);

	int32 GetLodCount() const;
	int32 GetFirstLoadedLod() const;
	static float32 GetLodBias();
	static int32 GetModelLod();
	ModelLod_t GetLod(int32 lod) const;
	int32 SelectLod(float32 screenSize, int32 currentLod) const;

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

	int32 GetMaterialCount() const WREN_BIND("getMaterialCount")
	{
		return m_MaterialNames.Count();
	}

	const char* GetMaterialName(int32 index) const
		WREN_BIND("getMaterialName(_)");

	const CVector3& GetAABBCenter() const WREN_BIND("getAABBCenter")
	{
		return m_AABBCenter;
	}

	const CVector3& GetAABBExtent() const WREN_BIND("getAABBExtent")
	{
		return m_AABBExtent;
	}

	void SetLoadState(AssetLoadState_t::Enum state)
	{
		m_LoadState = state;
	}

	int32 GetLoadState() const WREN_BIND("getLoadState")
	{
		return int32(m_LoadState);
	}

	void SetBounds(
		const CVector3& center,
		const CVector3& extent) WREN_BIND("setBounds(_,_)");

	IRenderer* GetRenderer() const
	{
		return m_pRenderer;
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
	bool UploadModel(IRenderer& renderer, const ModelData_t& model);
	void Draw(IRenderer& renderer) const;
private:
	void ReleaseBuffers();
	void CalculateBounds();

	CModel(const CModel&);
	CModel& operator=(const CModel&);

	CVertexLayout m_Layout;
	CUtlVector<float32> m_Vertices;
	CUtlVector<uint32> m_Indices;
	CUtlVector<SubMesh_t> m_SubMeshes;
	CUtlVector<CFixedString> m_MaterialNames;
	CVector3 m_AABBCenter;
	CVector3 m_AABBExtent;
	IRenderer* m_pRenderer;
	BufferHandle m_hVertexBuffer;
	BufferHandle m_hIndexBuffer;
	AssetLoadState_t::Enum m_LoadState;
	bool m_HasBoundsOverride;
	CUtlVector<ModelLod_t> m_Lods;
	int32 m_FirstLoadedLod;
};

#endif // MODEL_H
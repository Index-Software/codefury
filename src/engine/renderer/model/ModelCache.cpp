//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/model/ModelCache.h"
#include "renderer/model/Model.h"
#include "renderer/model/ModelData.h"
#include "renderer/model/ModelSerializer.h"
#include "utils/ByteOrder.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"
#include "utils/Utils.h"
#include "dbg.h"

struct ModelCacheEntry_t
{
	CFixedString m_Path;
	CModel* m_pData;

	ModelCacheEntry_t() :
		m_pData(CF_NULL)
	{
	}
};

static CUtlVector<ModelCacheEntry_t> s_Entries;

static void SwapGeometryEndianness(
	uint8* pVertices,
	uint32 vertexCount,
	uint8* pIndices,
	uint32 indexCount)
{
	for (uint32 i = 0; i < vertexCount; i++)
	{
		uint8* pVertex = pVertices + i * s_ModelStaticStride;
		for (uint32 j = 0; j < 3; j++)
		{
			SwapUint32InPlace(pVertex + j * 4);
		}

		for (uint32 j = 0; j < 6; j++)
		{
			SwapUint16InPlace(pVertex + 12 + j * 2);
		}
	}

	for (uint32 i = 0; i < indexCount; i++)
	{
		SwapUint16InPlace(pIndices + i * 2);
	}
}

static bool ReadModel(const char* pPath, ModelData_t& outModel)
{
	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(
		CFixedString(pPath));
	if (bytes.Count() == 0)
	{
		Error("[CModelCache] Failed to read %s\n", pPath);

		return false;
	}

	if (!CModelSerializer::Deserialize(bytes, outModel))
	{
		Error("[CModelCache] Invalid model %s\n", pPath);

		return false;
	}

	if (s_IsBigEndianHost)
	{
		SwapGeometryEndianness(
			outModel.m_Vertices.Base(),
			outModel.GetVertexCount(),
			outModel.m_Indices.Base(),
			outModel.GetIndexCount());
	}

	return true;
}

CRef<CModel> CModelCache::LoadFromFile(
	IRenderer* pRenderer,
	const char* pPath)
{
	if (!pRenderer)
	{
		return CRef<CModel>::Create();
	}

	IRenderer& renderer = *pRenderer;
	const CFixedString path(pPath);
	for (int32 i = 0; i < s_Entries.Count(); i++)
	{
		if (s_Entries[i].m_Path == path)
		{
			return CRef<CModel>(s_Entries[i].m_pData);
		}
	}

	ModelData_t model;
	if (!ReadModel(pPath, model))
	{
		return CRef<CModel>::Create();
	}

	CRef<CModel> pData = CRef<CModel>::Create();
	if (!pData.IsValid() || !pData->UploadModel(renderer, model))
	{
		Error("[CModelCache] Failed to upload %s\n", pPath);

		return CRef<CModel>::Create();
	}

	ModelCacheEntry_t entry;
	entry.m_Path = path;
	entry.m_pData = pData.Get();
	CRefCounted::SafeAddRef(entry.m_pData);
	s_Entries.AddToTail(entry);

	return pData;
}

void CModelCache::Release(CModel* pModel)
{
	for (int32 i = 0; i < s_Entries.Count(); i++)
	{
		if (s_Entries[i].m_pData == pModel)
		{
			CRefCounted::SafeRelease(s_Entries[i].m_pData);
			s_Entries.RemoveAt(i);

			return;
		}
	}
}

void CModelCache::ReleaseUnused()
{
	for (int32 i = s_Entries.Count() - 1; i >= 0; i--)
	{
		if (s_Entries[i].m_pData->GetRefCount() == 1)
		{
			CRefCounted::SafeRelease(s_Entries[i].m_pData);
			s_Entries.RemoveAt(i);
		}
	}
}

void CModelCache::ReleaseAll()
{
	for (int32 i = 0; i < s_Entries.Count(); i++)
	{
		CRefCounted::SafeRelease(s_Entries[i].m_pData);
	}

	s_Entries.RemoveAll();
}
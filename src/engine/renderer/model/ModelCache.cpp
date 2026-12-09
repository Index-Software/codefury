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
#include "utils/AssetCache.h"
#include "utils/ByteOrder.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"
#include "utils/Utils.h"
#include "dbg.h"

static CAssetCache<CModel> s_Cache;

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
	CRef<CModel> pCached = s_Cache.Find(path);
	if (pCached.IsValid())
	{
		return pCached;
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

	s_Cache.Add(path, pData.Get());

	return pData;
}

void CModelCache::Release(CModel* pModel)
{
	s_Cache.Release(pModel);
}

void CModelCache::ReleaseUnused()
{
	s_Cache.ReleaseUnused();
}

void CModelCache::ReleaseAll()
{
	s_Cache.ReleaseAll();
}
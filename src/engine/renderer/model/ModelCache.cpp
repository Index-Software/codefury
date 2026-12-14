//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/model/ModelCache.h"
#include "renderer/AssetLoadState.h"
#include "renderer/model/Model.h"
#include "renderer/model/ModelData.h"
#include "renderer/model/ModelSerializer.h"
#include "utils/AssetCache.h"
#include "utils/AsyncLoadQueue.h"
#include "utils/ByteOrder.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"
#include "utils/Utils.h"
#include "thread/Thread.h"
#include "dbg.h"
#include <stdio.h>

struct ModelLoadJob_t
{
	CRef<CModel> m_Model;
	CFixedString m_Path;
	ModelData_t m_Data;
	IRenderer* m_pRenderer;
	bool m_IsLoaded;
	int32 m_FirstLod;

	ModelLoadJob_t() :
		m_pRenderer(CF_NULL),
		m_IsLoaded(false),
		m_FirstLod(0)
	{
	}
};

static CAssetCache<CModel> s_Cache;
static CAssetCache<CModel> s_Pending;
static CAsyncLoadQueue<ModelLoadJob_t> s_LoadQueue;
static const int32 s_MaxCompletionsPerPoll = 2;
static CUtlVector<ModelLoadJob_t*> s_CompletedJobs;

static void FailJob(ModelLoadJob_t* pJob)
{
	CModel* pModel = pJob->m_Model.Get();
	if (pModel &&
		pModel->GetLoadState() == int32(AssetLoadState_t::Loading))
	{
		pModel->SetLoadState(AssetLoadState_t::Failed);
	}
}

static void SwapGeometryEndianness(
	uint8* pVertices,
	uint32 vertexCount,
	uint32 vertexStride,
	bool hasTangent,
	uint8* pIndices,
	uint32 indexCount)
{
	for (uint32 i = 0; i < vertexCount; i++)
	{
		uint8* pVertex = pVertices + i * vertexStride;
		for (uint32 j = 0; j < 3; j++)
		{
			SwapUint32InPlace(pVertex + j * 4);
		}

		for (uint32 j = 0; j < 6; j++)
		{
			SwapUint16InPlace(pVertex + 12 + j * 2);
		}

		if (hasTangent)
		{
			for (uint32 j = 0; j < 4; j++)
			{
				SwapUint16InPlace(pVertex + 28 + j * 2);
			}
		}
	}

	for (uint32 i = 0; i < indexCount; i++)
	{
		SwapUint16InPlace(pIndices + i * 2);
	}
}

struct CFileRangeReader : IModelRangeReader
{
	mutable FILE* m_pFile;

	CFileRangeReader() :
		m_pFile(CF_NULL)
	{
	}

	~CFileRangeReader()
	{
		Close();
	}

	bool Open(const char* pPath)
	{
		Close();
		m_pFile = fopen(pPath, "rb");

		return m_pFile != CF_NULL;
	}

	void Close()
	{
		if (m_pFile != CF_NULL)
		{
			fclose(m_pFile);
			m_pFile = CF_NULL;
		}
	}

	bool ReadRange(
		uint32 offset,
		uint8* pOutData,
		int32 size) const
	{
		if (size < 0 ||
			fseek(m_pFile, long(offset), SEEK_SET) != 0)
		{
			return false;
		}

		if (size == 0)
		{
			return true;
		}

		return fread(pOutData, 1, size_t(size), m_pFile) ==
			size_t(size);
	}

	int32 GetSize() const
	{
		if (m_pFile == CF_NULL ||
			fseek(m_pFile, 0, SEEK_END) != 0)
		{
			return -1;
		}

		const long position = ftell(m_pFile);

		return position < 0 ? -1 : int32(position);
	}
};

static bool ReadModel(
	const char* pPath,
	int32 firstLod,
	ModelData_t& outModel)
{
	if (!CUtils::FileExists(CFixedString(pPath)))
	{
		Error("[CModelCache] Failed to read %s\n", pPath);

		return false;
	}

	const CFixedString fullPath = CUtils::GetFullPath(
		CFixedString(pPath));
	CFileRangeReader reader;
	if (!reader.Open(fullPath.c_str()) ||
		!CModelSerializer::Deserialize(
			reader,
			firstLod,
			outModel))
	{
		Error("[CModelCache] Invalid model %s\n", pPath);

		return false;
	}

	if (s_IsBigEndianHost)
	{
		SwapGeometryEndianness(
			outModel.m_Vertices.Base(),
			outModel.GetVertexCount(),
			outModel.m_VertexStride,
			outModel.m_VertexLayout ==
				ModelVertexLayout_t::StaticTangent,
			outModel.m_Indices.Base(),
			outModel.GetIndexCount());
	}

	return true;
}

static void LoadModelJob(ModelLoadJob_t* pJob)
{
	pJob->m_IsLoaded = ReadModel(
		pJob->m_Path.c_str(),
		pJob->m_FirstLod,
		pJob->m_Data);
}

static void ApplyCompletions(bool isUnlimited)
{
	s_CompletedJobs.RemoveAll();
	if (isUnlimited)
	{
		s_LoadQueue.CollectCompletions(s_CompletedJobs);
	}
	else
	{
		s_LoadQueue.CollectCompletions(
			s_CompletedJobs,
			s_MaxCompletionsPerPoll);
	}

	for (int32 i = 0; i < s_CompletedJobs.Count(); i++)
	{
		ModelLoadJob_t* pJob = s_CompletedJobs[i];
		CModel* pModel = pJob->m_Model.Get();
		bool isLoaded = false;
		if (pModel && pJob->m_IsLoaded && pJob->m_pRenderer)
		{
			isLoaded = pModel->UploadModel(*pJob->m_pRenderer, pJob->m_Data);
			if (isLoaded)
			{
				pModel->SetLoadState(AssetLoadState_t::Loaded);
			}
			else
			{
				Error(
					"[CModelCache] Failed to upload %s\n",
					pJob->m_Path.c_str());
				pModel->SetLoadState(AssetLoadState_t::Failed);
			}
		}
		else if (pModel)
		{
			pModel->SetLoadState(AssetLoadState_t::Failed);
		}

		if (pModel && s_Pending.Find(pJob->m_Path).Get() == pModel)
		{
			s_Pending.Release(pModel);
			s_Cache.Add(pJob->m_Path, pModel);
		}

		CAsyncLoadQueue<ModelLoadJob_t>::DeleteJob(pJob);
	}

	s_CompletedJobs.RemoveAll();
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

	CRef<CModel> pPending = s_Pending.Find(path);
	if (pPending.IsValid())
	{
		while (pPending->GetLoadState() == int32(AssetLoadState_t::Loading))
		{
			PollAll();
			if (pPending->GetLoadState() ==
				int32(AssetLoadState_t::Loading))
			{
				CThread::Sleep(s_SyncLoadSleepMicroseconds);
			}
		}

		return s_Cache.Find(path);
	}

	CRef<CModel> pData = CRef<CModel>::Create();
	if (!pData.IsValid())
	{
		return pData;
	}

	ModelData_t model;
	if (!ReadModel(pPath, CModel::GetModelLod(), model))
	{
		pData->SetLoadState(AssetLoadState_t::Failed);
		s_Cache.Add(path, pData.Get());

		return pData;
	}

	if (!pData->UploadModel(renderer, model))
	{
		Error("[CModelCache] Failed to upload %s\n", pPath);
		pData->SetLoadState(AssetLoadState_t::Failed);
		s_Cache.Add(path, pData.Get());

		return pData;
	}

	pData->SetLoadState(AssetLoadState_t::Loaded);
	s_Cache.Add(path, pData.Get());

	return pData;
}

CRef<CModel> CModelCache::LoadFromFileAsync(
	IRenderer* pRenderer,
	const char* pPath)
{
	if (!pRenderer)
	{
		return CRef<CModel>::Create();
	}

	Poll();

	const CFixedString path(pPath);
	CRef<CModel> pCached = s_Cache.Find(path);
	if (pCached.IsValid())
	{
		return pCached;
	}

	CRef<CModel> pPending = s_Pending.Find(path);
	if (pPending.IsValid())
	{
		return pPending;
	}

	CRef<CModel> pData = CRef<CModel>::Create();
	if (!pData.IsValid())
	{
		return CRef<CModel>::Create();
	}

	pData->SetLoadState(AssetLoadState_t::Loading);
	s_Pending.Add(path, pData.Get());

	ModelLoadJob_t* pJob = s_LoadQueue.CreateJob();
	if (!pJob)
	{
		Warning(
			"[CModelCache] Failed to queue model %s, loading synchronously\n",
			pPath);
		s_Pending.Release(pData.Get());
		pData.Reset();

		return LoadFromFile(pRenderer, pPath);
	}

	pJob->m_Model = pData;
	pJob->m_Path = path;
	pJob->m_pRenderer = pRenderer;
	pJob->m_FirstLod = CModel::GetModelLod();

	if (!s_LoadQueue.Start(
			"ModelLoader",
			ThreadPriority_t::Low,
			128 * 1024,
			LoadModelJob) ||
		!s_LoadQueue.PushWithWait(pJob))
	{
		Warning(
			"[CModelCache] Failed to queue model %s, loading synchronously\n",
			pPath);
		CAsyncLoadQueue<ModelLoadJob_t>::DeleteJob(pJob);
		s_Pending.Release(pData.Get());
		pData.Reset();

		return LoadFromFile(pRenderer, pPath);
	}

	return pData;
}

void CModelCache::Poll()
{
	ApplyCompletions(false);
}

void CModelCache::PollAll()
{
	ApplyCompletions(true);
}

void CModelCache::Release(CModel* pModel)
{
	s_Cache.Release(pModel);
	s_Pending.Release(pModel);
}

static bool IsFailedModel(CModel* pModel)
{
	return pModel->GetLoadState() == int32(AssetLoadState_t::Failed);
}

void CModelCache::ReleaseUnused()
{
	s_Cache.ReleaseUnused(IsFailedModel);
}

void CModelCache::ReleaseAll()
{
	CUtlVector<ModelLoadJob_t*> completedJobs;
	CUtlVector<ModelLoadJob_t*> queuedJobs;
	s_LoadQueue.StopAndCollect(completedJobs, queuedJobs);
	for (int32 i = 0; i < completedJobs.Count(); i++)
	{
		FailJob(completedJobs[i]);
		CAsyncLoadQueue<ModelLoadJob_t>::DeleteJob(completedJobs[i]);
	}

	for (int32 i = 0; i < queuedJobs.Count(); i++)
	{
		FailJob(queuedJobs[i]);
		CAsyncLoadQueue<ModelLoadJob_t>::DeleteJob(queuedJobs[i]);
	}

	s_Pending.ReleaseAll();
	s_Cache.ReleaseAll();
}
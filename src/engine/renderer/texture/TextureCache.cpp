//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/texture/TextureCache.h"
#include "renderer/AssetLoadState.h"
#include "renderer/texture/Texture.h"
#include "renderer/texture/TextureData.h"
#include "renderer/TextureLayout.h"
#include "utils/AssetCache.h"
#include "utils/AsyncLoadQueue.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"
#include "thread/Thread.h"
#include "dbg.h"

struct TextureLoadJob_t
{
	CRef<CTexture> m_Texture;
	CFixedString m_Path;
	TextureData_t m_Data;
	TextureDesc_t m_Desc;
	CUtlVector<uint8> m_Payload;
	CUtlVector<uint8> m_Pixels;
	int32 m_Width;
	int32 m_Height;
	bool m_IsCacheLoad;
	bool m_IsImported;
	bool m_IsLoaded;

	TextureLoadJob_t() :
		m_Width(0),
		m_Height(0),
		m_IsCacheLoad(false),
		m_IsImported(false),
		m_IsLoaded(false)
	{
	}
};

static CAssetCache<CTexture> s_Cache;
static CAssetCache<CTexture> s_Pending;
static CAsyncLoadQueue<TextureLoadJob_t> s_LoadQueue;
static const int32 s_MaxCompletionsPerPoll = 2;
static CUtlVector<TextureLoadJob_t*> s_CompletedJobs;

static void FailJob(TextureLoadJob_t* pJob)
{
	CTexture* pTexture = pJob->m_Texture.Get();
	if (pTexture &&
		pTexture->GetLoadState() == int32(AssetLoadState_t::Loading))
	{
		pTexture->SetLoadState(AssetLoadState_t::Failed);
	}
}

static bool CreateDefaultTexture(CTexture& texture, TextureKind_t::Enum kind)
{
	CUtlVector<uint8> pixels;
	pixels.AddToTail(255);
	pixels.AddToTail(0);
	pixels.AddToTail(255);
	pixels.AddToTail(255);

	if (kind == TextureKind_t::Cube)
	{
		CUtlVector< CUtlVector<uint8> > faces;
		for (int32 i = 0; i < 6; i++)
		{
			faces.AddToTail(pixels);
		}

		return texture.CreateFromCubeMemory(1, faces);
	}

	return texture.CreateFromMemory(1, 1, pixels);
}

static void LoadTextureJob(TextureLoadJob_t* pJob)
{
	pJob->m_IsLoaded = CTexture::ReadTexture(
		pJob->m_Path.c_str(),
		pJob->m_Data,
		pJob->m_Desc,
		pJob->m_Payload,
		pJob->m_Pixels,
		pJob->m_Width,
		pJob->m_Height,
		pJob->m_IsImported);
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
		TextureLoadJob_t* pJob = s_CompletedJobs[i];
		CTexture* pTexture = pJob->m_Texture.Get();
		if (pTexture)
		{
			bool isLoaded = false;
			bool isCacheable = false;
			if (pJob->m_IsLoaded)
			{
				isLoaded = pJob->m_IsImported
					? pTexture->CreateFromImportedTexture(
						pJob->m_Data,
						pJob->m_Desc,
						pJob->m_Payload,
						pJob->m_Path.c_str(),
						true)
					: pTexture->CreateFromSourceImage(
						pJob->m_Pixels,
						pJob->m_Width,
						pJob->m_Height,
						pJob->m_Path.c_str());
			}
			else if (pJob->m_IsImported)
			{
				pTexture->CreateFromImportedTexture(
					pJob->m_Data,
					pJob->m_Desc,
					pJob->m_Payload,
					pJob->m_Path.c_str(),
					false);
			}

			if (isLoaded)
			{
				pTexture->SetLoadState(AssetLoadState_t::Loaded);
				isCacheable = true;
			}
			else
			{
				pTexture->SetLoadState(AssetLoadState_t::Failed);
			}

			if (pJob->m_IsCacheLoad)
			{
				if (!isLoaded &&
					CreateDefaultTexture(*pTexture, pTexture->GetKind()))
				{
					pTexture->SetLoadState(AssetLoadState_t::Failed);
					isCacheable = true;
				}

				if (isCacheable &&
					s_Pending.Find(pJob->m_Path).Get() == pTexture)
				{
					s_Cache.Add(pJob->m_Path, pTexture);
				}

				s_Pending.Release(pTexture);
			}
		}

		CAsyncLoadQueue<TextureLoadJob_t>::DeleteJob(pJob);
	}

	s_CompletedJobs.RemoveAll();
}

CRef<CTexture> CTextureCache::LoadFromFile(
	IRenderer* pRenderer,
	const char* pPath)
{
	if (!pRenderer)
	{
		return CRef<CTexture>();
	}

	const CFixedString path(pPath);
	CRef<CTexture> pCached = s_Cache.Find(path);
	if (pCached.IsValid())
	{
		return pCached;
	}

	CRef<CTexture> pPending = s_Pending.Find(path);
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

	CRef<CTexture> pData = CRef<CTexture>::Create(pRenderer);
	if (!pData.IsValid())
	{
		return CRef<CTexture>();
	}

	if (!pData->LoadFromFile(pPath))
	{
		if (!CreateDefaultTexture(*pData, pData->GetKind()))
		{
			return CRef<CTexture>();
		}

		pData->SetLoadState(AssetLoadState_t::Failed);
	}

	s_Cache.Add(path, pData.Get());

	return pData;
}

CRef<CTexture> CTextureCache::LoadFromFileAsync(
	IRenderer* pRenderer,
	const char* pPath)
{
	if (!pRenderer)
	{
		return CRef<CTexture>();
	}

	Poll();

	const CFixedString path(pPath);
	CRef<CTexture> pCached = s_Cache.Find(path);
	if (pCached.IsValid())
	{
		return pCached;
	}

	CRef<CTexture> pPending = s_Pending.Find(path);
	if (pPending.IsValid())
	{
		return pPending;
	}

	CRef<CTexture> pData = CRef<CTexture>::Create(pRenderer);
	if (!pData.IsValid())
	{
		return CRef<CTexture>();
	}

	s_Pending.Add(path, pData.Get());
	if (!EnqueueLoad(pData.Get(), pPath, true))
	{
		s_Pending.Release(pData.Get());

		return CRef<CTexture>();
	}

	return pData;
}

bool CTextureCache::EnqueueLoad(
	CTexture* pTexture,
	const char* pPath,
	bool isCacheLoad)
{
	if (!pTexture)
	{
		return false;
	}

	TextureLoadJob_t* pJob = s_LoadQueue.CreateJob();
	if (!pJob)
	{
		Error("[CTextureCache] Failed to enqueue texture load %s\n", pPath);

		return false;
	}

	pJob->m_Texture = CRef<CTexture>(pTexture);
	pJob->m_Path = CFixedString(pPath);
	pJob->m_IsCacheLoad = isCacheLoad;
	pTexture->SetLoadState(AssetLoadState_t::Loading);

	if (!s_LoadQueue.Start(
			"TextureLoader",
			ThreadPriority_t::Low,
			128 * 1024,
			LoadTextureJob) ||
		!s_LoadQueue.Push(pJob))
	{
		Error("[CTextureCache] Failed to enqueue texture load %s\n", pPath);
		CAsyncLoadQueue<TextureLoadJob_t>::DeleteJob(pJob);
		pTexture->SetLoadState(AssetLoadState_t::Unloaded);

		return false;
	}

	return true;
}

void CTextureCache::Poll()
{
	ApplyCompletions(false);
}

void CTextureCache::PollAll()
{
	ApplyCompletions(true);
}

void CTextureCache::Release(CTexture* pTexture)
{
	s_Cache.Release(pTexture);
	s_Pending.Release(pTexture);
}

void CTextureCache::ReleaseUnused()
{
	s_Cache.ReleaseUnused();
}

void CTextureCache::ReleaseAll()
{
	CUtlVector<TextureLoadJob_t*> completedJobs;
	CUtlVector<TextureLoadJob_t*> queuedJobs;
	s_LoadQueue.StopAndCollect(completedJobs, queuedJobs);
	for (int32 i = 0; i < completedJobs.Count(); i++)
	{
		FailJob(completedJobs[i]);
		CAsyncLoadQueue<TextureLoadJob_t>::DeleteJob(completedJobs[i]);
	}

	for (int32 i = 0; i < queuedJobs.Count(); i++)
	{
		FailJob(queuedJobs[i]);
		CAsyncLoadQueue<TextureLoadJob_t>::DeleteJob(queuedJobs[i]);
	}

	s_Pending.ReleaseAll();
	s_Cache.ReleaseAll();
}
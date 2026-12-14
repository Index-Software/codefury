//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ASYNC_LOAD_QUEUE_H
#define ASYNC_LOAD_QUEUE_H

#pragma once

#include "thread/LoaderThread.h"
#include "thread/Thread.h"
#include "thread/ThreadMutex.h"
#include "utils/UtlMemory.h"
#include "utils/UtlVector.h"
#include <new>

static const uint32 s_SyncLoadSleepMicroseconds = 100;
static const uint32 s_MaxQueueSpaceWaitMicroseconds = 1000 * 1000;
static const uint32 s_QueueSpaceWaitSleepMicroseconds = 1000;

template<typename Job_t>
class CAsyncLoadQueue
{
public:
	typedef void (*JobFunction_t)(Job_t* pJob);

	CAsyncLoadQueue() :
		m_pWorker(CF_NULL)
	{
	}

	~CAsyncLoadQueue()
	{
		m_Loader.Stop();
	}

	bool Start(
		const char* pName,
		ThreadPriority_t::Enum priority,
		uint32 stackSize,
		JobFunction_t pWorker)
	{
		if (m_Loader.IsRunning())
		{
			return true;
		}

		m_pWorker = pWorker;

		return m_Loader.Start(pName, priority, stackSize, Run, this);
	}

	bool Push(Job_t* pJob)
	{
		return m_Loader.Push(pJob);
	}

	bool PushWithWait(Job_t* pJob)
	{
		uint32 waited = 0;
		while (!Push(pJob))
		{
			if (!m_Loader.IsRunning() ||
				waited >= s_MaxQueueSpaceWaitMicroseconds)
			{
				return false;
			}

			CThread::Sleep(s_QueueSpaceWaitSleepMicroseconds);
			waited += s_QueueSpaceWaitSleepMicroseconds;
		}

		return true;
	}

	Job_t* CreateJob()
	{
		void* pMemory = CUtlMemory::Alloc(sizeof(Job_t));
		if (!pMemory)
		{
			return CF_NULL;
		}

		return new(pMemory) Job_t();
	}

	static void DeleteJob(Job_t* pJob)
	{
		if (pJob)
		{
			pJob->~Job_t();
			CUtlMemory::Free(pJob);
		}
	}

	void CollectCompletions(CUtlVector<Job_t*>& outJobs)
	{
		CollectCompletions(outJobs, -1);
	}

	void CollectCompletions(CUtlVector<Job_t*>& outJobs, int32 maxCount)
	{
		CThreadAutoLock lock(m_CompletionMutex);
		int32 count = m_Completions.Count();
		if (maxCount >= 0 && maxCount < count)
		{
			count = maxCount;
		}

		for (int32 i = 0; i < count; i++)
		{
			outJobs.AddToTail(m_Completions[i]);
		}

		for (int32 i = count; i < m_Completions.Count(); i++)
		{
			m_Completions[i - count] = m_Completions[i];
		}

		m_Completions.SetCount(m_Completions.Count() - count);
	}

	void StopAndCollect(
		CUtlVector<Job_t*>& outCompleted,
		CUtlVector<Job_t*>& outQueued)
	{
		m_Loader.Stop();
		CollectCompletions(outCompleted);

		Job_t* pJob = CF_NULL;
		while (m_Loader.PopQueued(pJob))
		{
			outQueued.AddToTail(pJob);
		}
	}

private:
	CAsyncLoadQueue(const CAsyncLoadQueue&);
	CAsyncLoadQueue& operator=(const CAsyncLoadQueue&);

	static void Run(void* pContext, Job_t* const& item)
	{
		CAsyncLoadQueue* pQueue = static_cast<CAsyncLoadQueue*>(pContext);
		if (pQueue->m_pWorker)
		{
			pQueue->m_pWorker(item);
		}

		{
			CThreadAutoLock lock(pQueue->m_CompletionMutex);
			pQueue->m_Completions.AddToTail(item);
		}
	}

	static const uint32 s_QueueSize = 16;

	CLoaderThread<Job_t*, s_QueueSize> m_Loader;
	CThreadMutex m_CompletionMutex;
	CUtlVector<Job_t*> m_Completions;
	JobFunction_t m_pWorker;
};

#endif // ASYNC_LOAD_QUEUE_H
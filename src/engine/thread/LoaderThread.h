//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef LOADER_THREAD_H
#define LOADER_THREAD_H

#pragma once

#include "audio/AudioQueue.h"
#include "thread/Thread.h"
#include "thread/ThreadEvent.h"

template<typename T, uint32 Size>
class CLoaderThread
{
public:
	typedef void (*LoaderFunction_t)(void* pContext, const T& item);

	CLoaderThread() :
		m_pFunction(CF_NULL),
		m_pContext(CF_NULL),
		m_IsRunning(false)
	{
	}

	~CLoaderThread()
	{
		Stop();
	}

	bool Start(
		const char* pName,
		ThreadPriority_t::Enum priority,
		uint32 stackSize,
		LoaderFunction_t pFunction,
		void* pContext)
	{
		if (m_IsRunning)
		{
			return true;
		}

		m_pFunction = pFunction;
		m_pContext = pContext;
		m_IsRunning = true;
		if (!m_Thread.Start(
			Run,
			this,
			pName,
			priority,
			stackSize))
		{
			m_IsRunning = false;

			return false;
		}

		return true;
	}

	void Stop()
	{
		if (!m_IsRunning)
		{
			return;
		}

		m_IsRunning = false;
		m_Event.Set();
		m_Thread.Join();
	}

	bool Push(const T& item)
	{
		if (!m_IsRunning || !m_Requests.Push(item))
		{
			return false;
		}

		m_Event.Set();

		return true;
	}

	bool PopQueued(T& outItem)
	{
		return m_Requests.Pop(outItem);
	}

	bool IsRunning() const
	{
		return m_IsRunning;
	}

private:
	CLoaderThread(const CLoaderThread&);
	CLoaderThread& operator=(const CLoaderThread&);

	static void Run(void* pArg)
	{
		CLoaderThread* pLoader = static_cast<CLoaderThread*>(pArg);
		while (pLoader->m_IsRunning)
		{
			pLoader->m_Event.Wait();

			T item;
			while (pLoader->m_IsRunning && pLoader->m_Requests.Pop(item))
			{
				pLoader->m_pFunction(pLoader->m_pContext, item);
			}
		}
	}

	CAudioQueue<T, Size> m_Requests;
	CThreadEvent m_Event;
	CThread m_Thread;
	LoaderFunction_t m_pFunction;
	void* m_pContext;
	volatile bool m_IsRunning;
};

#endif // LOADER_THREAD_H
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "thread/Thread.h"
#include "dbg.h"
#include <time.h>

CThread::CThread() :
	m_Thread(0),
	m_pFunction(CF_NULL),
	m_pArg(CF_NULL),
	m_IsStarted(false)
{
}

CThread::~CThread()
{
	Join();
}

bool CThread::Start(
	ThreadFunction_t pFunction,
	void* pArg,
	const char* pName,
	ThreadPriority_t::Enum,
	uint32 stackSize)
{
	if (m_IsStarted)
	{
		Error("[CThread] Thread %s is already started\n", pName);

		return false;
	}

	m_pFunction = pFunction;
	m_pArg = pArg;

	pthread_attr_t attributes;
	pthread_attr_init(&attributes);

	int32 result = pthread_attr_setstacksize(&attributes, stackSize);
	if (result == 0)
	{
		result = pthread_create(&m_Thread, &attributes, Entry, this);
	}

	pthread_attr_destroy(&attributes);
	if (result != 0)
	{
		Error("[CThread] Failed to create thread %s: %d\n", pName, result);

		return false;
	}

	pthread_setname_np(m_Thread, pName);
	m_IsStarted = true;

	return true;
}

void CThread::Join()
{
	if (!m_IsStarted)
	{
		return;
	}

	pthread_join(m_Thread, CF_NULL);
	m_IsStarted = false;
}

void CThread::Sleep(uint32 microseconds)
{
	timespec remaining;
	remaining.tv_sec = microseconds / 1000000;
	remaining.tv_nsec = (microseconds % 1000000) * 1000;
	nanosleep(&remaining, CF_NULL);
}

void* CThread::Entry(void* pArg)
{
	CThread* pThread = static_cast<CThread*>(pArg);
	pThread->m_pFunction(pThread->m_pArg);

	return CF_NULL;
}
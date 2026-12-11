//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "thread/Thread.h"
#include "dbg.h"
#include <sys/systime.h>

static const int32 s_HighPriority = 100;
static const int32 s_NormalPriority = 1001;
static const int32 s_LowPriority = 1500;

static int32 GetNativePriority(ThreadPriority_t::Enum priority)
{
	if (priority == ThreadPriority_t::High)
	{
		return s_HighPriority;
	}

	if (priority == ThreadPriority_t::Low)
	{
		return s_LowPriority;
	}

	return s_NormalPriority;
}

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
	ThreadPriority_t::Enum priority,
	uint32 stackSize)
{
	if (m_IsStarted)
	{
		Error("[CThread] Thread %s is already started\n", pName);

		return false;
	}

	m_pFunction = pFunction;
	m_pArg = pArg;

	const int32 result = sysThreadCreate(
		&m_Thread,
		Entry,
		this,
		GetNativePriority(priority),
		stackSize,
		THREAD_JOINABLE,
		const_cast<char*>(pName));
	if (result != 0)
	{
		Error("[CThread] Failed to create thread %s: %d\n", pName, result);

		return false;
	}

	m_IsStarted = true;

	return true;
}

void CThread::Join()
{
	if (!m_IsStarted)
	{
		return;
	}

	uint64 exitCode;
	sysThreadJoin(m_Thread, reinterpret_cast<u64*>(&exitCode));
	m_IsStarted = false;
}

void CThread::Sleep(uint32 microseconds)
{
	sysUsleep(microseconds);
}

void CThread::Entry(void* pArg)
{
	CThread* pThread = static_cast<CThread*>(pArg);
	pThread->m_pFunction(pThread->m_pArg);

	sysThreadExit(0);
}
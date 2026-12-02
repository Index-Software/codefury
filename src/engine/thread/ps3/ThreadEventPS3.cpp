//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "thread/ThreadEvent.h"
#include "dbg.h"

CThreadEvent::CThreadEvent() :
	m_Cond(0),
	m_Mutex(0),
	m_IsSignaled(false),
	m_IsCreated(false)
{
	sys_mutex_attr_t mutexAttributes;
	sysMutexAttrInitialize(mutexAttributes);

	int32 result = sysMutexCreate(&m_Mutex, &mutexAttributes);
	if (result != 0)
	{
		Error("[CThreadEvent] Failed to create mutex: %d\n", result);

		return;
	}

	sys_cond_attr_t condAttributes;
	sysCondAttrInitialize(condAttributes);

	result = sysCondCreate(&m_Cond, m_Mutex, &condAttributes);
	if (result != 0)
	{
		Error("[CThreadEvent] Failed to create condition: %d\n", result);
		sysMutexDestroy(m_Mutex);

		return;
	}

	m_IsCreated = true;
}

CThreadEvent::~CThreadEvent()
{
	if (m_IsCreated)
	{
		sysCondDestroy(m_Cond);
		sysMutexDestroy(m_Mutex);
	}
}

void CThreadEvent::Set()
{
	sysMutexLock(m_Mutex, 0);
	m_IsSignaled = true;
	sysCondSignal(m_Cond);
	sysMutexUnlock(m_Mutex);
}

void CThreadEvent::Wait()
{
	sysMutexLock(m_Mutex, 0);
	while (!m_IsSignaled)
	{
		const int32 result = sysCondWait(m_Cond, 0);
		if (result != 0)
		{
			Error("[CThreadEvent] Failed to wait: %d\n", result);
			sysMutexUnlock(m_Mutex);

			return;
		}
	}

	m_IsSignaled = false;
	sysMutexUnlock(m_Mutex);
}
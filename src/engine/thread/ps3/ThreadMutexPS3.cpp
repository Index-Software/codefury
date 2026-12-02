//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "thread/ThreadMutex.h"
#include "dbg.h"

CThreadMutex::CThreadMutex() :
	m_Mutex(0),
	m_IsCreated(false)
{
	sys_mutex_attr_t attributes;
	sysMutexAttrInitialize(attributes);

	const int32 result = sysMutexCreate(&m_Mutex, &attributes);
	if (result != 0)
	{
		Error("[CThreadMutex] Failed to create mutex: %d\n", result);

		return;
	}

	m_IsCreated = true;
}

CThreadMutex::~CThreadMutex()
{
	if (m_IsCreated)
	{
		sysMutexDestroy(m_Mutex);
	}
}

void CThreadMutex::Lock()
{
	sysMutexLock(m_Mutex, 0);
}

void CThreadMutex::Unlock()
{
	sysMutexUnlock(m_Mutex);
}
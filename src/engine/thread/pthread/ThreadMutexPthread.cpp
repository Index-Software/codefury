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
	m_IsCreated(false)
{
	const int32 result = pthread_mutex_init(&m_Mutex, CF_NULL);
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
		pthread_mutex_destroy(&m_Mutex);
	}
}

void CThreadMutex::Lock()
{
	pthread_mutex_lock(&m_Mutex);
}

void CThreadMutex::Unlock()
{
	pthread_mutex_unlock(&m_Mutex);
}
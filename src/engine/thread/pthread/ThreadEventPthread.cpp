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
	m_IsSignaled(false),
	m_IsCreated(false)
{
	int32 result = pthread_mutex_init(&m_Mutex, CF_NULL);
	if (result != 0)
	{
		Error("[CThreadEvent] Failed to create mutex: %d\n", result);

		return;
	}

	result = pthread_cond_init(&m_Cond, CF_NULL);
	if (result != 0)
	{
		Error("[CThreadEvent] Failed to create condition: %d\n", result);
		pthread_mutex_destroy(&m_Mutex);

		return;
	}

	m_IsCreated = true;
}

CThreadEvent::~CThreadEvent()
{
	if (m_IsCreated)
	{
		pthread_cond_destroy(&m_Cond);
		pthread_mutex_destroy(&m_Mutex);
	}
}

void CThreadEvent::Set()
{
	pthread_mutex_lock(&m_Mutex);
	m_IsSignaled = true;
	pthread_cond_signal(&m_Cond);
	pthread_mutex_unlock(&m_Mutex);
}

void CThreadEvent::Wait()
{
	pthread_mutex_lock(&m_Mutex);
	while (!m_IsSignaled)
	{
		pthread_cond_wait(&m_Cond, &m_Mutex);
	}

	m_IsSignaled = false;
	pthread_mutex_unlock(&m_Mutex);
}
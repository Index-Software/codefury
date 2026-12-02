//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef THREAD_MUTEX_H
#define THREAD_MUTEX_H

#pragma once

#include "thread/ThreadNative.h"

class CThreadMutex
{
public:
	CThreadMutex();
	~CThreadMutex();

	void Lock();
	void Unlock();
private:
	CThreadMutex(const CThreadMutex&);
	CThreadMutex& operator=(const CThreadMutex&);

	NativeMutex m_Mutex;
	bool m_IsCreated;
};

class CThreadAutoLock
{
public:
	explicit CThreadAutoLock(CThreadMutex& mutex) :
		m_Mutex(mutex)
	{
		m_Mutex.Lock();
	}

	~CThreadAutoLock()
	{
		m_Mutex.Unlock();
	}
private:
	CThreadAutoLock(const CThreadAutoLock&);
	CThreadAutoLock& operator=(const CThreadAutoLock&);

	CThreadMutex& m_Mutex;
};

#endif // THREAD_MUTEX_H
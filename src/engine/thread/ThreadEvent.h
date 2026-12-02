//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef THREAD_EVENT_H
#define THREAD_EVENT_H

#pragma once

#include "thread/ThreadNative.h"

class CThreadEvent
{
public:
	CThreadEvent();
	~CThreadEvent();

	void Set();
	void Wait();
private:
	CThreadEvent(const CThreadEvent&);
	CThreadEvent& operator=(const CThreadEvent&);

	NativeCond m_Cond;
	NativeMutex m_Mutex;
	bool m_IsSignaled;
	bool m_IsCreated;
};

#endif // THREAD_EVENT_H
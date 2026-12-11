//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef THREAD_H
#define THREAD_H

#pragma once

#include "thread/ThreadNative.h"

typedef void (*ThreadFunction_t)(void* pArg);

struct ThreadPriority_t
{
	enum Enum
	{
		Low,
		Normal,
		High
	};
};

class CThread
{
public:
	CThread();
	~CThread();

	bool Start(
		ThreadFunction_t pFunction,
		void* pArg,
		const char* pName,
		ThreadPriority_t::Enum priority,
		uint32 stackSize);
	void Join();
	static void Sleep(uint32 microseconds);
private:
	CThread(const CThread&);
	CThread& operator=(const CThread&);

#ifdef PLATFORM_PS3
	static void Entry(void* pArg);
#else // PLATFORM_PS3
	static void* Entry(void* pArg);
#endif // !PLATFORM_PS3

	NativeThread m_Thread;
	ThreadFunction_t m_pFunction;
	void* m_pArg;
	bool m_IsStarted;
};

#endif // THREAD_H
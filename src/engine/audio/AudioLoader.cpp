//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "audio/AudioLoader.h"

static const char* s_pLoaderName = "AudioLoader";
static const uint32 s_LoaderStackSize = 128 * 1024;

CAudioLoader::CAudioLoader() :
	m_pFunction(CF_NULL),
	m_pContext(CF_NULL),
	m_IsRunning(false)
{
}

CAudioLoader::~CAudioLoader()
{
	Stop();
}

bool CAudioLoader::Start(AudioLoadFunction_t pFunction, void* pContext)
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
		s_pLoaderName,
		ThreadPriority_t::Low,
		s_LoaderStackSize))
	{
		m_IsRunning = false;

		return false;
	}

	return true;
}

void CAudioLoader::Stop()
{
	if (!m_IsRunning)
	{
		return;
	}

	m_IsRunning = false;
	m_Event.Set();
	m_Thread.Join();
}

bool CAudioLoader::Push(uint32 soundIndex)
{
	if (!m_IsRunning || !m_Requests.Push(soundIndex))
	{
		return false;
	}

	m_Event.Set();

	return true;
}

void CAudioLoader::Run(void* pArg)
{
	CAudioLoader* pLoader = static_cast<CAudioLoader*>(pArg);
	while (pLoader->m_IsRunning)
	{
		pLoader->m_Event.Wait();

		uint32 soundIndex;
		while (pLoader->m_IsRunning && pLoader->m_Requests.Pop(soundIndex))
		{
			pLoader->m_pFunction(pLoader->m_pContext, soundIndex);
		}
	}
}
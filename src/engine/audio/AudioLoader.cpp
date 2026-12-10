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
	m_pContext(CF_NULL)
{
}

CAudioLoader::~CAudioLoader()
{
	Stop();
}

bool CAudioLoader::Start(AudioLoadFunction_t pFunction, void* pContext)
{
	if (m_Loader.IsRunning())
	{
		return true;
	}

	m_pFunction = pFunction;
	m_pContext = pContext;

	return m_Loader.Start(
		s_pLoaderName,
		ThreadPriority_t::Low,
		s_LoaderStackSize,
		Run,
		this);
}

void CAudioLoader::Stop()
{
	m_Loader.Stop();
}

bool CAudioLoader::Push(uint32 soundIndex)
{
	return m_Loader.Push(soundIndex);
}

void CAudioLoader::Run(void* pContext, const uint32& item)
{
	CAudioLoader* pLoader = static_cast<CAudioLoader*>(pContext);
	pLoader->m_pFunction(pLoader->m_pContext, item);
}
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef AUDIO_LOADER_H
#define AUDIO_LOADER_H

#pragma once

#include "thread/LoaderThread.h"

static const uint32 s_AudioLoadQueueSize = 128;

typedef void (*AudioLoadFunction_t)(void* pContext, uint32 soundIndex);

class CAudioLoader
{
public:
	CAudioLoader();
	~CAudioLoader();

	bool Start(AudioLoadFunction_t pFunction, void* pContext);
	void Stop();

	bool Push(uint32 soundIndex);
private:
	CAudioLoader(const CAudioLoader&);
	CAudioLoader& operator=(const CAudioLoader&);

	static void Run(void* pContext, const uint32& item);

	CLoaderThread<uint32, s_AudioLoadQueueSize> m_Loader;
	AudioLoadFunction_t m_pFunction;
	void* m_pContext;
};

#endif // AUDIO_LOADER_H
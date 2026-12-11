//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TEXTURE_CACHE_H
#define TEXTURE_CACHE_H

#pragma once

#include "utils/RefCounted.h"
#include "WrenBind.h"

class CTexture;
class IRenderer;

class CTextureCache
{
public:
	static CRef<CTexture> LoadFromFile(
		IRenderer* pRenderer,
		const char* pPath);
	static CRef<CTexture> LoadFromFileAsync(
		IRenderer* pRenderer,
		const char* pPath);
	static bool EnqueueLoad(
		CTexture* pTexture,
		const char* pPath,
		bool isCacheLoad);
	static void Poll();
	static void PollAll();
	static void Release(CTexture* pTexture) WREN_BIND_STATIC("release(_)");
	static void ReleaseUnused() WREN_BIND_STATIC("releaseUnused()");
	static void ReleaseAll();
};

#endif // TEXTURE_CACHE_H
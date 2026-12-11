//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODEL_CACHE_H
#define MODEL_CACHE_H

#pragma once

#include "utils/RefCounted.h"
#include "WrenBind.h"

class CModel;
class IRenderer;

class CModelCache
{
public:
	static CRef<CModel> LoadFromFile(
		IRenderer* pRenderer,
		const char* pPath);
	static CRef<CModel> LoadFromFileAsync(
		IRenderer* pRenderer,
		const char* pPath);
	static void Poll();
	static void PollAll();
	static void Release(CModel* pModel) WREN_BIND_STATIC("release(_)");
	static void ReleaseUnused() WREN_BIND_STATIC("releaseUnused()");
	static void ReleaseAll();
};

#endif // MODEL_CACHE_H
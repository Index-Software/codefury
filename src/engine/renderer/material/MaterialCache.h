//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MATERIAL_CACHE_H
#define MATERIAL_CACHE_H

#pragma once

#include "utils/RefCounted.h"
#include "WrenBind.h"

class CMaterial;
class IRenderer;

class CMaterialCache
{
public:
	static CRef<CMaterial> LoadFromFile(
		IRenderer* pRenderer,
		const char* pPath);
	static void Release(CMaterial* pMaterial) WREN_BIND_STATIC("release(_)");
	static void ReleaseUnused() WREN_BIND_STATIC("releaseUnused()");
	static void ReleaseAll();
};

#endif // MATERIAL_CACHE_H
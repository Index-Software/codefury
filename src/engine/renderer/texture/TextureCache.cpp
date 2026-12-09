//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/texture/TextureCache.h"
#include "renderer/texture/Texture.h"
#include "renderer/TextureLayout.h"
#include "utils/AssetCache.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

static CAssetCache<CTexture> s_Cache;

static bool CreateDefaultTexture(CTexture& texture, TextureKind_t::Enum kind)
{
	CUtlVector<uint8> pixels;
	pixels.AddToTail(255);
	pixels.AddToTail(0);
	pixels.AddToTail(255);
	pixels.AddToTail(255);

	if (kind == TextureKind_t::Cube)
	{
		CUtlVector< CUtlVector<uint8> > faces;
		for (int32 i = 0; i < 6; i++)
		{
			faces.AddToTail(pixels);
		}

		return texture.CreateFromCubeMemory(1, faces);
	}

	return texture.CreateFromMemory(1, 1, pixels);
}

CRef<CTexture> CTextureCache::LoadFromFile(
	IRenderer* pRenderer,
	const char* pPath)
{
	if (!pRenderer)
	{
		return CRef<CTexture>();
	}

	const CFixedString path(pPath);
	CRef<CTexture> pCached = s_Cache.Find(path);
	if (pCached.IsValid())
	{
		return pCached;
	}

	CRef<CTexture> pData = CRef<CTexture>::Create(pRenderer);
	if (!pData.IsValid())
	{
		return CRef<CTexture>();
	}

	if (!pData->LoadFromFile(pPath) &&
		!CreateDefaultTexture(*pData, pData->GetKind()))
	{
		return CRef<CTexture>();
	}

	s_Cache.Add(path, pData.Get());

	return pData;
}

void CTextureCache::Release(CTexture* pTexture)
{
	s_Cache.Release(pTexture);
}

void CTextureCache::ReleaseUnused()
{
	s_Cache.ReleaseUnused();
}

void CTextureCache::ReleaseAll()
{
	s_Cache.ReleaseAll();
}
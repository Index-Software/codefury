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
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

struct TextureCacheEntry_t
{
	CFixedString m_Path;
	CTexture* m_pData;

	TextureCacheEntry_t() :
		m_pData(CF_NULL)
	{
	}
};

static CUtlVector<TextureCacheEntry_t> s_Entries;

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
	for (int32 i = 0; i < s_Entries.Count(); i++)
	{
		if (s_Entries[i].m_Path == path)
		{
			return CRef<CTexture>(s_Entries[i].m_pData);
		}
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

	TextureCacheEntry_t entry;
	entry.m_Path = path;
	entry.m_pData = pData.Get();
	CRefCounted::SafeAddRef(entry.m_pData);
	s_Entries.AddToTail(entry);

	return pData;
}

void CTextureCache::Release(CTexture* pTexture)
{
	for (int32 i = 0; i < s_Entries.Count(); i++)
	{
		if (s_Entries[i].m_pData == pTexture)
		{
			CRefCounted::SafeRelease(s_Entries[i].m_pData);
			s_Entries.RemoveAt(i);

			return;
		}
	}
}

void CTextureCache::ReleaseUnused()
{
	for (int32 i = s_Entries.Count() - 1; i >= 0; i--)
	{
		if (s_Entries[i].m_pData->GetRefCount() == 1)
		{
			CRefCounted::SafeRelease(s_Entries[i].m_pData);
			s_Entries.RemoveAt(i);
		}
	}
}

void CTextureCache::ReleaseAll()
{
	for (int32 i = 0; i < s_Entries.Count(); i++)
	{
		CRefCounted::SafeRelease(s_Entries[i].m_pData);
	}

	s_Entries.RemoveAll();
}
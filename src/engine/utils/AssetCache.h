//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ASSET_CACHE_H
#define ASSET_CACHE_H

#pragma once

#include "utils/FixedString.h"
#include "utils/RefCounted.h"
#include "utils/UtlVector.h"

template <class T>
struct AssetCacheEntry_t
{
	CFixedString m_Path;
	T* m_pData;

	AssetCacheEntry_t() :
		m_pData(CF_NULL)
	{
	}
};

template <class T>
class CAssetCache
{
public:
	CRef<T> Find(const CFixedString& path) const
	{
		for (int32 i = 0; i < m_Entries.Count(); i++)
		{
			if (m_Entries[i].m_Path == path)
			{
				return CRef<T>(m_Entries[i].m_pData);
			}
		}

		return CRef<T>();
	}

	void Add(const CFixedString& path, T* pData)
	{
		AssetCacheEntry_t<T> entry;
		entry.m_Path = path;
		entry.m_pData = pData;
		CRefCounted::SafeAddRef(entry.m_pData);
		m_Entries.AddToTail(entry);
	}

	void Release(T* pData)
	{
		for (int32 i = 0; i < m_Entries.Count(); i++)
		{
			if (m_Entries[i].m_pData == pData)
			{
				CRefCounted::SafeRelease(m_Entries[i].m_pData);
				m_Entries.RemoveAt(i);

				return;
			}
		}
	}

	void ReleaseUnused(bool (*pShouldRelease)(T*) = CF_NULL)
	{
		for (int32 i = m_Entries.Count() - 1; i >= 0; i--)
		{
			T* pData = m_Entries[i].m_pData;
			if (pData->GetRefCount() == 1 ||
				(pShouldRelease && pShouldRelease(pData)))
			{
				CRefCounted::SafeRelease(pData);
				m_Entries.RemoveAt(i);
			}
		}
	}

	void ReleaseAll()
	{
		for (int32 i = 0; i < m_Entries.Count(); i++)
		{
			CRefCounted::SafeRelease(m_Entries[i].m_pData);
		}

		m_Entries.RemoveAll();
	}
private:
	CUtlVector< AssetCacheEntry_t<T> > m_Entries;
};

#endif // ASSET_CACHE_H
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ASSET_DATABASE_H
#define ASSET_DATABASE_H

#pragma once

#include <string.h>

#include "platform.h"
#include "utils/FixedString.h"

struct AssetType_t
{
	enum Enum
	{
		Model = 0,
		Texture = 1,
		Material = 2
	};
};

struct AssetGUID_t
{
	uint8 m_Data[16];

	AssetGUID_t()
	{
		memset(m_Data, 0, sizeof(m_Data));
	}

	bool operator==(const AssetGUID_t& other) const
	{
		return memcmp(m_Data, other.m_Data, sizeof(m_Data)) == 0;
	}

	bool IsValid() const
	{
		for (int32 i = 0; i < int32(sizeof(m_Data)); i++)
		{
			if (m_Data[i] != 0)
			{
				return true;
			}
		}

		return false;
	}
};

struct AssetEntry_t
{
	CFixedString m_Path;
	AssetGUID_t m_GUID;
	AssetType_t::Enum m_Type;

	AssetEntry_t() :
		m_Type(AssetType_t::Model)
	{
	}
};

class CAssetDatabase
{
public:
	static bool Load(const char* pPath);
	static const AssetEntry_t* FindByGUID(const AssetGUID_t& guid);
	static const AssetEntry_t* FindByPath(const char* pPath);
	static int32 GetCount();
	static bool IsLoaded();
};

#endif // ASSET_DATABASE_H
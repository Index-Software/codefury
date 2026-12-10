//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "utils/AssetDatabase.h"
#include "utils/ByteStream.h"
#include "utils/Utils.h"
#include "utils/UtlVector.h"
#include "dbg.h"
#include <string.h>

static const uint32 s_AssetDatabaseMagic =
	uint32('A') |
	(uint32('S') << 8) |
	(uint32('D') << 16) |
	(uint32('B') << 24);
static const uint32 s_AssetDatabaseVersion = 1;
static const int32 s_MaxAssetPathLength = 1024;

static CUtlVector<AssetEntry_t> s_Entries;
static bool s_IsLoaded = false;

static bool FailLoad(const char* pPath)
{
	Warning("[CAssetDatabase] Failed to load %s\n", pPath);
	s_Entries.RemoveAll();
	s_IsLoaded = false;

	return false;
}

bool CAssetDatabase::Load(const char* pPath)
{
	s_Entries.RemoveAll();
	s_IsLoaded = false;
	if (!pPath)
	{
		Warning("[CAssetDatabase] Failed to load asset database\n");

		return false;
	}

	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(
		CFixedString(pPath));
	if (bytes.Count() == 0)
	{
		return FailLoad(pPath);
	}

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic = 0;
	uint32 version = 0;
	uint32 entryCount = 0;
	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint32(version) ||
		!reader.ReadUint32(entryCount))
	{
		return FailLoad(pPath);
	}

	if (magic != s_AssetDatabaseMagic ||
		version != s_AssetDatabaseVersion ||
		entryCount > uint32(bytes.Count() / 20))
	{
		return FailLoad(pPath);
	}

	CUtlVector<AssetEntry_t> entries;
	entries.SetCount(int32(entryCount));
	for (int32 i = 0; i < int32(entryCount); i++)
	{
		AssetEntry_t& entry = entries[i];
		uint8 type = 0;
		uint16 pathLength = 0;
		if (!reader.ReadBytes(entry.m_GUID.m_Data, 16) ||
			!reader.ReadBytes(&type, 1) ||
			!reader.ReadUint16(pathLength))
		{
			return FailLoad(pPath);
		}

		if (!entry.m_GUID.IsValid() ||
			type > uint8(AssetType_t::Material) ||
			pathLength == 0 ||
			pathLength >= s_MaxAssetPathLength)
		{
			return FailLoad(pPath);
		}

		if (i > 0 &&
			memcmp(
				entries[i - 1].m_GUID.m_Data,
				entry.m_GUID.m_Data,
				sizeof(entry.m_GUID.m_Data)) >= 0)
		{
			return FailLoad(pPath);
		}

		char pathBuffer[s_MaxAssetPathLength];
		if (!reader.ReadBytes(pathBuffer, int32(pathLength)))
		{
			return FailLoad(pPath);
		}

		pathBuffer[pathLength] = 0;
		for (int32 j = 0; j < int32(pathLength); j++)
		{
			if (pathBuffer[j] == 0)
			{
				return FailLoad(pPath);
			}
		}

		entry.m_Type = AssetType_t::Enum(type);
		entry.m_Path = pathBuffer;
	}

	if (reader.m_Offset != bytes.Count())
	{
		return FailLoad(pPath);
	}

	s_Entries = entries;
	s_IsLoaded = true;

	return true;
}

const AssetEntry_t* CAssetDatabase::FindByGUID(const AssetGUID_t& guid)
{
	int32 low = 0;
	int32 high = s_Entries.Count() - 1;
	while (low <= high)
	{
		const int32 middle = low + (high - low) / 2;
		const int32 comparison = memcmp(
			guid.m_Data,
			s_Entries[middle].m_GUID.m_Data,
			sizeof(guid.m_Data));
		if (comparison == 0)
		{
			return &s_Entries[middle];
		}

		if (comparison < 0)
		{
			high = middle - 1;
		}
		else
		{
			low = middle + 1;
		}
	}

	return CF_NULL;
}

const AssetEntry_t* CAssetDatabase::FindByPath(const char* pPath)
{
	if (!pPath)
	{
		return CF_NULL;
	}

	for (int32 i = 0; i < s_Entries.Count(); i++)
	{
		if (strcmp(s_Entries[i].m_Path.c_str(), pPath) == 0)
		{
			return &s_Entries[i];
		}
	}

	return CF_NULL;
}

int32 CAssetDatabase::GetCount()
{
	return s_Entries.Count();
}

bool CAssetDatabase::IsLoaded()
{
	return s_IsLoaded;
}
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
static const int32 s_AssetDatabaseHeaderSize = int32(sizeof(uint32)) * 3;
static const int32 s_MinAssetEntrySize =
	int32(sizeof(AssetGUID_t)) +
	int32(sizeof(uint8)) +
	int32(sizeof(uint16));

static CUtlVector<AssetEntry_t> s_Entries;
static bool s_IsLoaded = false;

static bool FailLoad(const char* pPath)
{
	Error("[CAssetDatabase] Failed to load %s\n", pPath);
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
		Error("[CAssetDatabase] Failed to load asset database\n");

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

	if (bytes.Count() < s_AssetDatabaseHeaderSize ||
		magic != s_AssetDatabaseMagic ||
		version != s_AssetDatabaseVersion ||
		entryCount > uint32(
			(bytes.Count() - s_AssetDatabaseHeaderSize) /
			s_MinAssetEntrySize))
	{
		return FailLoad(pPath);
	}

	CUtlVector<AssetEntry_t> entries;
	for (int32 i = 0; i < int32(entryCount); i++)
	{
		AssetEntry_t entry;
		uint8 type = 0;
		uint16 pathLength = 0;
		if (!reader.ReadBytes(entry.m_GUID.m_Data, 16) ||
			!reader.ReadBytes(&type, 1) ||
			!reader.ReadUint16(pathLength))
		{
			return FailLoad(pPath);
		}

		if (!reader.CanRead(int32(pathLength)))
		{
			return FailLoad(pPath);
		}

		const char* pPathData = reinterpret_cast<const char*>(
			reader.m_pData + reader.m_Offset);
		if (!reader.Seek(reader.m_Offset + int32(pathLength)))
		{
			return FailLoad(pPath);
		}

		if (!entry.m_GUID.IsValid())
		{
			char guidBuffer[33];
			entry.m_GUID.WriteHex(guidBuffer);
			Warning(
				"[CAssetDatabase] Invalid entry %d (GUID %s): zero GUID\n",
				i,
				guidBuffer);

			continue;
		}

		if (type > uint8(AssetType_t::Material))
		{
			char guidBuffer[33];
			entry.m_GUID.WriteHex(guidBuffer);
			Warning(
				"[CAssetDatabase] Invalid entry %d (GUID %s): unknown type\n",
				i,
				guidBuffer);

			continue;
		}

		if (pathLength == 0)
		{
			char guidBuffer[33];
			entry.m_GUID.WriteHex(guidBuffer);
			Warning(
				"[CAssetDatabase] Invalid entry %d (GUID %s): empty path\n",
				i,
				guidBuffer);

			continue;
		}

		if (pathLength >= s_MaxAssetPathLength)
		{
			char guidBuffer[33];
			entry.m_GUID.WriteHex(guidBuffer);
			Warning(
				"[CAssetDatabase] Invalid entry %d (GUID %s): path too long\n",
				i,
				guidBuffer);

			continue;
		}

		char pathBuffer[s_MaxAssetPathLength];
		memcpy(pathBuffer, pPathData, size_t(pathLength));
		pathBuffer[pathLength] = 0;
		bool isValidPath = true;
		for (int32 j = 0; j < int32(pathLength); j++)
		{
			if (pPathData[j] == 0)
			{
				isValidPath = false;

				break;
			}
		}

		if (!isValidPath)
		{
			char guidBuffer[33];
			entry.m_GUID.WriteHex(guidBuffer);
			Warning(
				"[CAssetDatabase] Invalid entry %d (GUID %s): NUL in path\n",
				i,
				guidBuffer);

			continue;
		}

		entry.m_Type = AssetType_t::Enum(type);
		entry.m_Path = pathBuffer;

		bool hasDuplicateGUID = false;
		int32 insertIndex = entries.Count();
		if (entries.Count() > 0)
		{
			const int32 lastComparison = memcmp(
				entry.m_GUID.m_Data,
				entries[entries.Count() - 1].m_GUID.m_Data,
				sizeof(entry.m_GUID.m_Data));
			if (lastComparison == 0)
			{
				hasDuplicateGUID = true;
			}
			else if (lastComparison < 0)
			{
				int32 low = 0;
				int32 high = entries.Count();
				while (low < high)
				{
					const int32 middle = low + (high - low) / 2;
					const int32 comparison = memcmp(
						entry.m_GUID.m_Data,
						entries[middle].m_GUID.m_Data,
						sizeof(entry.m_GUID.m_Data));
					if (comparison <= 0)
					{
						high = middle;
					}
					else
					{
						low = middle + 1;
					}
				}

				insertIndex = low;
				if (insertIndex < entries.Count() &&
					memcmp(
						entry.m_GUID.m_Data,
						entries[insertIndex].m_GUID.m_Data,
						sizeof(entry.m_GUID.m_Data)) == 0)
				{
					hasDuplicateGUID = true;
				}
			}
		}

		if (hasDuplicateGUID)
		{
			char guidBuffer[33];
			entry.m_GUID.WriteHex(guidBuffer);
			Warning(
				"[CAssetDatabase] Invalid entry %d (GUID %s): duplicate GUID\n",
				i,
				guidBuffer);

			continue;
		}

		if (insertIndex == entries.Count())
		{
			entries.AddToTail(entry);
		}
		else
		{
			entries.InsertBefore(insertIndex, entry);
		}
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
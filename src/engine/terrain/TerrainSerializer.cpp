//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "terrain/TerrainSerializer.h"
#include "terrain/TerrainData.h"
#include "renderer/texture/TextureData.h"
#include "renderer/TextureLayout.h"
#include "utils/ByteStream.h"
#include "dbg.h"
#include <float.h>
#include <string.h>

static const uint32 s_WorldMagic =
	uint32('T') |
	(uint32('E') << 8) |
	(uint32('R') << 16) |
	(uint32('W') << 24);
static const uint32 s_RegionMagic =
	uint32('T') |
	(uint32('E') << 8) |
	(uint32('R') << 16) |
	(uint32('R') << 24);
static const int32 s_WorldFixedHeaderSize = 32;
static const int32 s_WorldFixedHeaderSizeV2 = 33;
static const int32 s_PaletteEntrySize = 20;
static const int32 s_PaletteEntrySizeV2 = 36;
static const int32 s_RegionHeaderSize = 28;
static const int32 s_NodeRecordSize = 52;
static const int32 s_HeightsSize =
	int32(s_TerrainNodeSamples * s_TerrainNodeSamples * 2);

static bool IsFinite(float32 value)
{
	return value == value && value <= FLT_MAX && value >= -FLT_MAX;
}

static bool IsPowerOfTwo(uint32 value)
{
	return value != 0 && (value & (value - 1)) == 0;
}

static int32 Log2(uint32 value)
{
	int32 result = 0;
	while ((uint32(1) << result) < value)
	{
		result++;
	}

	return result;
}

static uint64 WorldHeaderSize(
	uint32 paletteCount,
	uint32 regionsPerSide,
	uint32 nodeCount,
	uint32 version)
{
	const int32 fixedSize = version >= 2
		? s_WorldFixedHeaderSizeV2
		: s_WorldFixedHeaderSize;
	const int32 entrySize = version >= 2
		? s_PaletteEntrySizeV2
		: s_PaletteEntrySize;

	return uint64(fixedSize) +
		uint64(paletteCount) * uint64(entrySize) +
		uint64(4) +
		uint64(regionsPerSide) * uint64(regionsPerSide) +
		uint64(4) +
		uint64(nodeCount) * uint64(s_NodeRecordSize);
}

static uint64 RegionHeaderSize(uint32 nodeCount)
{
	return uint64(s_RegionHeaderSize) +
		uint64(nodeCount) * uint64(s_NodeRecordSize);
}

static uint32 ExpectedRegionsPerSide(uint32 nodesPerSide, uint32 regionLevel)
{
	if (regionLevel >= uint32(Log2(nodesPerSide)))
	{
		return 1;
	}

	return nodesPerSide >> regionLevel;
}

static uint64 ExpectedWorldNodeCount(
	uint32 nodesPerSide,
	uint32 regionLevel,
	uint32 rootLevel)
{
	uint64 total = 0;
	for (uint32 level = regionLevel + 1; level <= rootLevel; level++)
	{
		const uint64 side = uint64(nodesPerSide >> level);
		total += side * side;
	}

	return total;
}

static uint64 ExpectedRegionNodeCount(uint32 maxLevel)
{
	if (maxLevel > 30)
	{
		return uint64(-1);
	}

	uint64 total = 0;
	uint64 count = 1;
	for (uint32 level = 0; level <= maxLevel; level++)
	{
		total += count;
		count *= 4;
	}

	return total;
}

static uint32 ExpectedTextureBlobSize(
	uint32 width,
	uint32 height,
	TextureFormat_t::Enum format,
	uint32 mipCount)
{
	TextureDesc_t desc;
	desc.m_Kind = TextureKind_t::Texture2D;
	desc.m_Format = format;
	desc.m_Width = width;
	desc.m_Height = height;
	desc.m_MipCount = mipCount;

	return uint32(s_TexturePayloadOffset) +
		CTextureLayout::GetTexturePayloadByteSize(desc);
}

static bool IsValidRecordFields(const TerrainNodeRecord_t& record)
{
	if (record.m_Flags != 0 || record.m_Reserved != 0 ||
		!IsFinite(record.m_MinH) || !IsFinite(record.m_MaxH) ||
		!IsFinite(record.m_LodError) ||
		record.m_MinH > record.m_MaxH || record.m_LodError < 0.0f ||
		(record.m_Level == 0 && record.m_LodError != 0.0f))
	{
		return false;
	}

	return true;
}

static bool IsValidPaletteSlots(
	const TerrainNodeRecord_t& record,
	int32 paletteCount,
	bool hasWeights)
{
	const int32 limit = paletteCount < 0
		? int32(s_TerrainMaxPalette)
		: paletteCount;
	bool hasSeenUnused = false;
	for (int32 i = 0; i < 4; i++)
	{
		const uint8 index = record.m_Palette[i];
		if (index == 0xFF)
		{
			hasSeenUnused = true;

			continue;
		}

		if (hasSeenUnused || int32(index) >= limit)
		{
			return false;
		}
	}

	if (hasWeights)
	{
		return record.m_Palette[0] != 0xFF;
	}

	return record.m_Palette[0] == 0xFF;
}

static bool IsBlockInside(
	uint32 offset,
	uint32 size,
	uint32 payloadStart,
	uint32 fileSize)
{
	return offset >= payloadStart &&
		uint64(offset) + uint64(size) <= uint64(fileSize);
}

static bool IsSortedAfter(
	const TerrainNodeRecord_t& previous,
	const TerrainNodeRecord_t& record)
{
	if (previous.m_Level != record.m_Level)
	{
		return previous.m_Level > record.m_Level;
	}

	if (previous.m_IZ != record.m_IZ)
	{
		return previous.m_IZ < record.m_IZ;
	}

	return previous.m_IX < record.m_IX;
}

static bool IsValidWorldData(
	const TerrainWorldData_t& data,
	uint32 fileSize,
	uint32 version)
{
	if (!IsPowerOfTwo(data.m_NodesPerSide))
	{
		return false;
	}

	const uint32 rootLevel = uint32(Log2(data.m_NodesPerSide));
	if (uint32(data.m_LevelCount) != rootLevel + 1 ||
		uint32(data.m_NodeQuads) != s_TerrainNodeQuads ||
		uint32(data.m_RegionLevel) > rootLevel ||
		uint32(data.m_MaterialLevels) > uint32(data.m_LevelCount) ||
		data.m_WeightsSizeLog2 < 4 || data.m_WeightsSizeLog2 > 8 ||
		data.m_BaseColorTileSizeLog2 < 6 ||
		data.m_BaseColorTileSizeLog2 > 10 ||
		(data.m_BaseColorMinLevel != 0xFF &&
			uint32(data.m_BaseColorMinLevel) > rootLevel) ||
		data.m_Palette.Count() > int32(s_TerrainMaxPalette) ||
		data.m_DetailBlend > uint8(TerrainDetailBlend_t::Multiply) ||
		!IsFinite(data.m_SampleSpacing) ||
		!IsFinite(data.m_HeightMin) || !IsFinite(data.m_HeightMax) ||
		data.m_SampleSpacing <= 0.0f ||
		data.m_HeightMin >= data.m_HeightMax)
	{
		return false;
	}

	for (int32 i = 0; i < data.m_Palette.Count(); i++)
	{
		if (!IsFinite(data.m_Palette[i].m_Tiling) ||
			data.m_Palette[i].m_Tiling <= 0.0f)
		{
			return false;
		}
	}

	const uint32 expectedRegions = ExpectedRegionsPerSide(
		data.m_NodesPerSide,
		data.m_RegionLevel);
	if (data.m_RegionsPerSide != expectedRegions ||
		uint64(data.m_RegionPresent.Count()) !=
			uint64(expectedRegions) * uint64(expectedRegions))
	{
		return false;
	}

	for (int32 i = 0; i < data.m_RegionPresent.Count(); i++)
	{
		if (data.m_RegionPresent[i] > 1)
		{
			return false;
		}
	}

	if (uint64(data.m_NodeRecords.Count()) != ExpectedWorldNodeCount(
			data.m_NodesPerSide,
			data.m_RegionLevel,
			rootLevel))
	{
		return false;
	}

	const uint64 payloadStart64 = WorldHeaderSize(
		uint32(data.m_Palette.Count()),
		data.m_RegionsPerSide,
		uint32(data.m_NodeRecords.Count()),
		version);
	if (payloadStart64 > uint64(fileSize))
	{
		return false;
	}

	const uint32 payloadStart = uint32(payloadStart64);
	const uint32 weightsSize = uint32(1) << data.m_WeightsSizeLog2;
	const uint32 baseColorSize = uint32(1) << data.m_BaseColorTileSizeLog2;
	const uint32 expectedWeightsSize = ExpectedTextureBlobSize(
		weightsSize,
		weightsSize,
		TextureFormat_t::ARGB8,
		s_TerrainWeightsMipCount);
	const uint32 expectedBaseColorSize = ExpectedTextureBlobSize(
		baseColorSize,
		baseColorSize,
		TextureFormat_t::BC1,
		CTextureLayout::GetFullMipCount(baseColorSize, baseColorSize));
	for (int32 i = 0; i < data.m_NodeRecords.Count(); i++)
	{
		const TerrainNodeRecord_t& record = data.m_NodeRecords[i];
		if (i > 0 &&
			!IsSortedAfter(data.m_NodeRecords[i - 1], record))
		{
			return false;
		}

		if (!IsValidRecordFields(record) ||
			uint32(record.m_Level) <= uint32(data.m_RegionLevel) ||
			uint32(record.m_Level) > rootLevel)
		{
			return false;
		}

		const uint32 nodesPerSide =
			data.m_NodesPerSide >> record.m_Level;
		if (record.m_IX >= nodesPerSide || record.m_IZ >= nodesPerSide ||
			record.m_HeightsSize != uint32(s_HeightsSize) ||
			!IsBlockInside(
				record.m_HeightsOffset,
				record.m_HeightsSize,
				payloadStart,
				fileSize))
		{
			return false;
		}

		const bool hasWeights = record.m_WeightsOffset != 0 ||
			record.m_WeightsSize != 0;
		if (hasWeights &&
			(record.m_WeightsOffset == 0 || record.m_WeightsSize == 0 ||
				uint32(record.m_Level) >=
					uint32(data.m_MaterialLevels) ||
				data.m_Palette.Count() == 0 ||
				record.m_WeightsSize != expectedWeightsSize ||
				!IsBlockInside(
					record.m_WeightsOffset,
					record.m_WeightsSize,
					payloadStart,
					fileSize)))
		{
			return false;
		}

		const bool hasBaseColor = record.m_BaseColorOffset != 0 ||
			record.m_BaseColorSize != 0;
		if (hasBaseColor &&
			(record.m_BaseColorOffset == 0 ||
				record.m_BaseColorSize == 0 ||
				data.m_BaseColorMinLevel == 0xFF ||
				uint32(record.m_Level) <
					uint32(data.m_BaseColorMinLevel) ||
				record.m_BaseColorSize != expectedBaseColorSize ||
				!IsBlockInside(
					record.m_BaseColorOffset,
					record.m_BaseColorSize,
					payloadStart,
					fileSize)))
		{
			return false;
		}

		if (!IsValidPaletteSlots(
				record,
				data.m_Palette.Count(),
				hasWeights))
		{
			return false;
		}
	}

	return true;
}

static bool IsValidRegionData(
	const TerrainRegionData_t& data,
	uint32 fileSize)
{
	if (data.m_NodeRecords.Count() == 0)
	{
		return false;
	}

	for (int32 i = 1; i < data.m_NodeRecords.Count(); i++)
	{
		if (!IsSortedAfter(
				data.m_NodeRecords[i - 1],
				data.m_NodeRecords[i]))
		{
			return false;
		}
	}

	const uint32 maxLevel = data.m_NodeRecords[0].m_Level;
	if (uint64(data.m_NodeRecords.Count()) !=
		ExpectedRegionNodeCount(maxLevel))
	{
		return false;
	}

	const uint64 payloadStart64 = RegionHeaderSize(
		uint32(data.m_NodeRecords.Count()));
	if (payloadStart64 > uint64(fileSize))
	{
		return false;
	}

	const uint32 payloadStart = uint32(payloadStart64);
	for (int32 i = 0; i < data.m_NodeRecords.Count(); i++)
	{
		const TerrainNodeRecord_t& record = data.m_NodeRecords[i];
		if (!IsValidRecordFields(record) ||
			uint32(record.m_Level) > maxLevel)
		{
			return false;
		}

		const uint32 shift = maxLevel - record.m_Level;
		if (shift >= 32 ||
			(record.m_IX >> shift) != data.m_RX ||
			(record.m_IZ >> shift) != data.m_RZ ||
			record.m_HeightsSize != uint32(s_HeightsSize) ||
			!IsBlockInside(
				record.m_HeightsOffset,
				record.m_HeightsSize,
				payloadStart,
				fileSize))
		{
			return false;
		}

		const bool hasWeights = record.m_WeightsOffset != 0 ||
			record.m_WeightsSize != 0;
		if (hasWeights &&
			(record.m_WeightsOffset == 0 || record.m_WeightsSize == 0 ||
				!IsBlockInside(
					record.m_WeightsOffset,
					record.m_WeightsSize,
					payloadStart,
					fileSize)))
		{
			return false;
		}

		const bool hasBaseColor = record.m_BaseColorOffset != 0 ||
			record.m_BaseColorSize != 0;
		if (hasBaseColor &&
			(record.m_BaseColorOffset == 0 ||
				record.m_BaseColorSize == 0 ||
				!IsBlockInside(
					record.m_BaseColorOffset,
					record.m_BaseColorSize,
					payloadStart,
					fileSize)))
		{
			return false;
		}

		if (!IsValidPaletteSlots(record, -1, hasWeights))
		{
			return false;
		}
	}

	return true;
}

static bool ReadNodeRecord(
	ByteReader_t& reader,
	TerrainNodeRecord_t& outRecord)
{
	return reader.ReadBytes(&outRecord.m_Level, 1) &&
		reader.ReadBytes(&outRecord.m_Flags, 1) &&
		reader.ReadUint16(outRecord.m_Reserved) &&
		reader.ReadUint32(outRecord.m_IX) &&
		reader.ReadUint32(outRecord.m_IZ) &&
		reader.ReadFloat32(outRecord.m_MinH) &&
		reader.ReadFloat32(outRecord.m_MaxH) &&
		reader.ReadFloat32(outRecord.m_LodError) &&
		reader.ReadUint32(outRecord.m_HeightsOffset) &&
		reader.ReadUint32(outRecord.m_HeightsSize) &&
		reader.ReadUint32(outRecord.m_WeightsOffset) &&
		reader.ReadUint32(outRecord.m_WeightsSize) &&
		reader.ReadBytes(outRecord.m_Palette, 4) &&
		reader.ReadUint32(outRecord.m_BaseColorOffset) &&
		reader.ReadUint32(outRecord.m_BaseColorSize);
}

static void WriteNodeRecord(
	ByteWriter_t& writer,
	const TerrainNodeRecord_t& record)
{
	writer.WriteBytes(&record.m_Level, 1);
	writer.WriteBytes(&record.m_Flags, 1);
	writer.WriteUint16(record.m_Reserved);
	writer.WriteUint32(record.m_IX);
	writer.WriteUint32(record.m_IZ);
	writer.WriteFloat32(record.m_MinH);
	writer.WriteFloat32(record.m_MaxH);
	writer.WriteFloat32(record.m_LodError);
	writer.WriteUint32(record.m_HeightsOffset);
	writer.WriteUint32(record.m_HeightsSize);
	writer.WriteUint32(record.m_WeightsOffset);
	writer.WriteUint32(record.m_WeightsSize);
	writer.WriteBytes(record.m_Palette, 4);
	writer.WriteUint32(record.m_BaseColorOffset);
	writer.WriteUint32(record.m_BaseColorSize);
}

static bool ParseWorld(
	const CUtlVector<uint8>& bytes,
	TerrainWorldData_t& outData)
{
	if (bytes.Count() < s_WorldFixedHeaderSize)
	{
		Error(
			"[CTerrainSerializer] field \"header\": expected "
			"at least %d bytes, got %d\n",
			s_WorldFixedHeaderSize,
			bytes.Count());

		return false;
	}

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic = 0;
	uint16 version = 0;
	uint16 flags = 0;
	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint16(version) ||
		!reader.ReadUint16(flags) ||
		!reader.ReadFloat32(outData.m_SampleSpacing) ||
		!reader.ReadFloat32(outData.m_HeightMin) ||
		!reader.ReadFloat32(outData.m_HeightMax) ||
		!reader.ReadUint32(outData.m_NodesPerSide) ||
		!reader.ReadBytes(&outData.m_LevelCount, 1) ||
		!reader.ReadBytes(&outData.m_NodeQuads, 1) ||
		!reader.ReadBytes(&outData.m_RegionLevel, 1) ||
		!reader.ReadBytes(&outData.m_MaterialLevels, 1) ||
		!reader.ReadBytes(&outData.m_BaseColorMinLevel, 1) ||
		!reader.ReadBytes(&outData.m_WeightsSizeLog2, 1) ||
		!reader.ReadBytes(&outData.m_BaseColorTileSizeLog2, 1))
	{
		Error(
			"[CTerrainSerializer] field \"header\": expected "
			"at least %d bytes, got %d\n",
			s_WorldFixedHeaderSize,
			bytes.Count());

		return false;
	}

	uint8 paletteCount = 0;
	if (!reader.ReadBytes(&paletteCount, 1) ||
		magic != s_WorldMagic ||
		(version != 1 && version != s_TerrainWorldVersion) ||
		flags != 0 ||
		uint32(paletteCount) > s_TerrainMaxPalette)
	{
		Error(
			"[CTerrainSerializer] field \"magic\": expected "
			"0x%08x, got 0x%08x; field \"version\": expected "
			"1 or %u, got %u; field \"flags\": expected 0, "
			"got %u; field \"paletteCount\": expected at "
			"most %u, got %u\n",
			s_WorldMagic,
			magic,
			static_cast<unsigned int>(s_TerrainWorldVersion),
			static_cast<unsigned int>(version),
			static_cast<unsigned int>(flags),
			static_cast<unsigned int>(s_TerrainMaxPalette),
			static_cast<unsigned int>(paletteCount));

		return false;
	}

	outData.m_Version = version;
	if (version >= 2 &&
		(!reader.ReadBytes(&outData.m_DetailBlend, 1) ||
			outData.m_DetailBlend >
				uint8(TerrainDetailBlend_t::Multiply)))
	{
		return false;
	}

	outData.m_Palette.SetCount(int32(paletteCount));
	for (int32 i = 0; i < int32(paletteCount); i++)
	{
		TerrainPaletteEntry_t& entry = outData.m_Palette[i];
		if (!reader.ReadBytes(entry.m_GUID.m_Data, 16) ||
			!reader.ReadFloat32(entry.m_Tiling) ||
			(version >= 2 &&
				!reader.ReadBytes(
					entry.m_DetailNormalGUID.m_Data,
					16)))
		{
			return false;
		}
	}

	if (!reader.ReadUint32(outData.m_RegionsPerSide) ||
		!IsPowerOfTwo(outData.m_NodesPerSide))
	{
		return false;
	}

	const uint32 rootLevel = uint32(Log2(outData.m_NodesPerSide));
	if (uint32(outData.m_LevelCount) != rootLevel + 1 ||
		uint32(outData.m_RegionLevel) > rootLevel)
	{
		return false;
	}

	const uint32 expectedRegions = ExpectedRegionsPerSide(
		outData.m_NodesPerSide,
		outData.m_RegionLevel);
	if (outData.m_RegionsPerSide != expectedRegions)
	{
		return false;
	}

	const uint64 presentCount =
		uint64(expectedRegions) * uint64(expectedRegions);
	if (presentCount > uint64(reader.m_Size - reader.m_Offset))
	{
		return false;
	}

	outData.m_RegionPresent.SetCount(int32(presentCount));
	if (presentCount > 0 &&
		!reader.ReadBytes(
			outData.m_RegionPresent.Base(),
			int32(presentCount)))
	{
		return false;
	}

	uint32 nodeCount = 0;
	if (!reader.ReadUint32(nodeCount) ||
		uint64(nodeCount) != ExpectedWorldNodeCount(
			outData.m_NodesPerSide,
			outData.m_RegionLevel,
			rootLevel))
	{
		return false;
	}

	const uint64 recordBytes = uint64(nodeCount) * uint64(s_NodeRecordSize);
	if (recordBytes >
		uint64(reader.m_Size - reader.m_Offset))
	{
		return false;
	}

	outData.m_NodeRecords.SetCount(int32(nodeCount));
	for (int32 i = 0; i < int32(nodeCount); i++)
	{
		if (!ReadNodeRecord(reader, outData.m_NodeRecords[i]))
		{
			return false;
		}
	}

	if (!IsValidWorldData(outData, uint32(bytes.Count()), version))
	{
		return false;
	}

	const uint32 payloadStart = uint32(WorldHeaderSize(
		paletteCount,
		outData.m_RegionsPerSide,
		nodeCount,
		version));
	const int32 payloadSize = bytes.Count() - int32(payloadStart);
	outData.m_Payload.SetCount(payloadSize);
	if (payloadSize > 0 &&
		(!reader.Seek(int32(payloadStart)) ||
			!reader.ReadBytes(outData.m_Payload.Base(), payloadSize)))
	{
		return false;
	}

	return reader.m_Offset == bytes.Count();
}

static bool ParseRegion(
	const CUtlVector<uint8>& bytes,
	TerrainRegionData_t& outData,
	bool isHeaderOnly,
	uint32 fileSize)
{
	if (bytes.Count() < s_RegionHeaderSize)
	{
		Error(
			"[CTerrainSerializer] field \"header\": expected "
			"at least %d bytes, got %d\n",
			s_RegionHeaderSize,
			bytes.Count());

		return false;
	}

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic = 0;
	uint16 version = 0;
	uint16 flags = 0;
	uint32 nodeCount = 0;
	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint16(version) ||
		!reader.ReadUint16(flags) ||
		!reader.ReadUint32(outData.m_RX) ||
		!reader.ReadUint32(outData.m_RZ) ||
		!reader.ReadUint64(outData.m_ContentHash) ||
		!reader.ReadUint32(nodeCount) ||
		magic != s_RegionMagic ||
		version != s_TerrainRegionVersion || flags != 0 ||
		nodeCount == 0)
	{
		Error(
			"[CTerrainSerializer] field \"magic\": expected "
			"0x%08x, got 0x%08x; field \"version\": expected "
			"%u, got %u; field \"flags\": expected 0, got "
			"%u; field \"nodeCount\": expected at least 1, "
			"got %u\n",
			s_RegionMagic,
			magic,
			static_cast<unsigned int>(s_TerrainRegionVersion),
			static_cast<unsigned int>(version),
			static_cast<unsigned int>(flags),
			nodeCount);

		return false;
	}

	const uint64 recordBytes = uint64(nodeCount) * uint64(s_NodeRecordSize);
	if (recordBytes >
		uint64(reader.m_Size - reader.m_Offset))
	{
		return false;
	}

	outData.m_NodeRecords.SetCount(int32(nodeCount));
	for (int32 i = 0; i < int32(nodeCount); i++)
	{
		if (!ReadNodeRecord(reader, outData.m_NodeRecords[i]))
		{
			return false;
		}
	}

	if (!IsValidRegionData(outData, fileSize))
	{
		return false;
	}

	if (isHeaderOnly)
	{
		return reader.m_Offset == bytes.Count();
	}

	const uint32 payloadStart = uint32(RegionHeaderSize(nodeCount));
	const int32 payloadSize = bytes.Count() - int32(payloadStart);
	outData.m_Payload.SetCount(payloadSize);
	if (payloadSize > 0 &&
		(!reader.Seek(int32(payloadStart)) ||
			!reader.ReadBytes(outData.m_Payload.Base(), payloadSize)))
	{
		return false;
	}

	return reader.m_Offset == bytes.Count();
}

uint32 CTerrainSerializer::GetWorldPayloadOffset(
	uint32 paletteCount,
	uint32 regionsPerSide,
	uint32 nodeCount,
	uint32 version)
{
	return uint32(WorldHeaderSize(
		paletteCount,
		regionsPerSide,
		nodeCount,
		version));
}

uint32 CTerrainSerializer::GetRegionPayloadOffset(uint32 nodeCount)
{
	return uint32(RegionHeaderSize(nodeCount));
}

bool CTerrainSerializer::Serialize(
	const TerrainWorldData_t& data,
	CUtlVector<uint8>& outBytes)
{
	const uint64 fileSize64 = WorldHeaderSize(
		uint32(data.m_Palette.Count()),
		data.m_RegionsPerSide,
		uint32(data.m_NodeRecords.Count()),
		uint32(s_TerrainWorldVersion)) +
		uint64(data.m_Payload.Count());
	if (fileSize64 > 0x7fffffff)
	{
		return false;
	}

	const uint32 fileSize = uint32(fileSize64);
	if (!IsValidWorldData(data, fileSize, uint32(s_TerrainWorldVersion)))
	{
		return false;
	}

	outBytes.SetCount(int32(fileSize));
	ByteWriter_t writer = { outBytes.Base(), 0 };
	writer.WriteZeros(int32(fileSize));
	writer.Seek(0);

	writer.WriteUint32(s_WorldMagic);
	writer.WriteUint16(s_TerrainWorldVersion);
	writer.WriteUint16(0);
	writer.WriteFloat32(data.m_SampleSpacing);
	writer.WriteFloat32(data.m_HeightMin);
	writer.WriteFloat32(data.m_HeightMax);
	writer.WriteUint32(data.m_NodesPerSide);
	writer.WriteBytes(&data.m_LevelCount, 1);
	writer.WriteBytes(&data.m_NodeQuads, 1);
	writer.WriteBytes(&data.m_RegionLevel, 1);
	writer.WriteBytes(&data.m_MaterialLevels, 1);
	writer.WriteBytes(&data.m_BaseColorMinLevel, 1);
	writer.WriteBytes(&data.m_WeightsSizeLog2, 1);
	writer.WriteBytes(&data.m_BaseColorTileSizeLog2, 1);
	const uint8 paletteCount = uint8(data.m_Palette.Count());
	writer.WriteBytes(&paletteCount, 1);
	writer.WriteBytes(&data.m_DetailBlend, 1);
	for (int32 i = 0; i < data.m_Palette.Count(); i++)
	{
		const TerrainPaletteEntry_t& entry = data.m_Palette[i];
		writer.WriteBytes(entry.m_GUID.m_Data, 16);
		writer.WriteFloat32(entry.m_Tiling);
		writer.WriteBytes(entry.m_DetailNormalGUID.m_Data, 16);
	}

	writer.WriteUint32(data.m_RegionsPerSide);
	if (data.m_RegionPresent.Count() > 0)
	{
		writer.WriteBytes(
			data.m_RegionPresent.Base(),
			data.m_RegionPresent.Count());
	}

	writer.WriteUint32(uint32(data.m_NodeRecords.Count()));
	for (int32 i = 0; i < data.m_NodeRecords.Count(); i++)
	{
		WriteNodeRecord(writer, data.m_NodeRecords[i]);
	}

	if (data.m_Payload.Count() > 0)
	{
		writer.WriteBytes(data.m_Payload.Base(), data.m_Payload.Count());
	}

	return writer.m_Offset == int32(fileSize);
}

bool CTerrainSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	TerrainWorldData_t& outData)
{
	outData = TerrainWorldData_t();
	if (!ParseWorld(bytes, outData))
	{
		outData = TerrainWorldData_t();

		return false;
	}

	return true;
}

bool CTerrainSerializer::Serialize(
	const TerrainRegionData_t& data,
	CUtlVector<uint8>& outBytes)
{
	if (data.m_NodeRecords.Count() <= 0)
	{
		return false;
	}

	const uint64 fileSize64 = RegionHeaderSize(
		uint32(data.m_NodeRecords.Count())) +
		uint64(data.m_Payload.Count());
	if (fileSize64 > 0x7fffffff)
	{
		return false;
	}

	const uint32 fileSize = uint32(fileSize64);
	if (!IsValidRegionData(data, fileSize))
	{
		return false;
	}

	outBytes.SetCount(int32(fileSize));
	ByteWriter_t writer = { outBytes.Base(), 0 };
	writer.WriteZeros(int32(fileSize));
	writer.Seek(0);

	writer.WriteUint32(s_RegionMagic);
	writer.WriteUint16(s_TerrainRegionVersion);
	writer.WriteUint16(0);
	writer.WriteUint32(data.m_RX);
	writer.WriteUint32(data.m_RZ);
	writer.WriteUint64(data.m_ContentHash);
	writer.WriteUint32(uint32(data.m_NodeRecords.Count()));
	for (int32 i = 0; i < data.m_NodeRecords.Count(); i++)
	{
		WriteNodeRecord(writer, data.m_NodeRecords[i]);
	}

	if (data.m_Payload.Count() > 0)
	{
		writer.WriteBytes(data.m_Payload.Base(), data.m_Payload.Count());
	}

	return writer.m_Offset == int32(fileSize);
}

bool CTerrainSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	TerrainRegionData_t& outData)
{
	outData = TerrainRegionData_t();
	if (!ParseRegion(bytes, outData, false, uint32(bytes.Count())))
	{
		outData = TerrainRegionData_t();

		return false;
	}

	return true;
}

bool CTerrainSerializer::DeserializeRegionHeader(
	const CUtlVector<uint8>& headerBytes,
	uint32 fileSize,
	TerrainRegionData_t& outData)
{
	outData = TerrainRegionData_t();
	if (!ParseRegion(headerBytes, outData, true, fileSize))
	{
		outData = TerrainRegionData_t();

		return false;
	}

	return true;
}
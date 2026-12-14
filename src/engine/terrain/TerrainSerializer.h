//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TERRAIN_SERIALIZER_H
#define TERRAIN_SERIALIZER_H

#pragma once

#include "utils/UtlVector.h"

struct TerrainWorldData_t;
struct TerrainRegionData_t;

class CTerrainSerializer
{
public:
	static uint32 GetWorldPayloadOffset(
		uint32 paletteCount,
		uint32 regionsPerSide,
		uint32 nodeCount,
		uint32 version);
	static uint32 GetRegionPayloadOffset(uint32 nodeCount);
	static bool Serialize(
		const TerrainWorldData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		TerrainWorldData_t& outData);
	static bool Serialize(
		const TerrainRegionData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		TerrainRegionData_t& outData);
	static bool DeserializeRegionHeader(
		const CUtlVector<uint8>& headerBytes,
		uint32 fileSize,
		TerrainRegionData_t& outData);
};

#endif // TERRAIN_SERIALIZER_H
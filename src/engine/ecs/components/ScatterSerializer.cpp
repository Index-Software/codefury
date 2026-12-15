//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ecs/components/ScatterSerializer.h"
#include "ecs/components/ScatterData.h"
#include "renderer/model/ModelData.h"
#include "utils/ByteStream.h"
#include "utils/FixedString.h"
#include "utils/Utils.h"
#include "dbg.h"

static const uint32 s_FileMagic =
	uint32('S') |
	(uint32('C') << 8) |
	(uint32('A') << 16) |
	(uint32('T') << 24);

static bool ParseScatterData(
	const CUtlVector<uint8>& bytes,
	ScatterData_t& outData)
{
	if (bytes.Count() < s_ScatterDataHeaderSize)
	{
		Error(
			"[CScatter] field \"header\": expected at "
			"least %d bytes, got %d\n",
			s_ScatterDataHeaderSize,
			bytes.Count());

		return false;
	}

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic = 0;
	uint32 version = 0;
	uint32 instanceCount = 0;
	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint32(version) ||
		!reader.ReadUint32(instanceCount))
	{
		Error("[CScatter] field \"header\": truncated header\n");

		return false;
	}

	const uint64 expectedSize = uint64(s_ScatterDataHeaderSize) +
		uint64(instanceCount) * uint64(s_ScatterDataInstanceSize);
	if (magic != s_FileMagic ||
		version != s_ScatterDataVersion ||
		instanceCount > s_ScatterDataMaxInstances ||
		expectedSize != uint64(bytes.Count()))
	{
		Error(
			"[CScatter] field \"magic\": expected "
			"0x%08x, got 0x%08x; field \"version\": expected "
			"%u, got %u; field \"instanceCount\": expected at "
			"most %u, got %u for %d bytes\n",
			s_FileMagic,
			magic,
			static_cast<unsigned int>(s_ScatterDataVersion),
			static_cast<unsigned int>(version),
			s_ScatterDataMaxInstances,
			static_cast<unsigned int>(instanceCount),
			bytes.Count());

		return false;
	}

	ScatterData_t parsed;
	parsed.m_Instances.SetCount(int32(instanceCount));
	for (int32 i = 0; i < parsed.m_Instances.Count(); i++)
	{
		ScatterInstanceData_t& instance = parsed.m_Instances[i];
		float32 values[5];
		for (int32 j = 0; j < 5; j++)
		{
			if (!reader.ReadFloat32(values[j]))
			{
				Error(
					"[CScatter] field \"instances\": "
					"instance %d is truncated\n",
					i);

				return false;
			}
		}

		for (int32 j = 0; j < 5; j++)
		{
			if (!IsFinite(values[j]))
			{
				Error(
					"[CScatter] field \"instances\": "
					"instance %d has a non-finite value\n",
					i);

				return false;
			}
		}

		instance.m_X = values[0];
		instance.m_Y = values[1];
		instance.m_Z = values[2];
		instance.m_Yaw = values[3];
		instance.m_Scale = values[4];
	}

	outData = parsed;

	return true;
}

bool CScatterSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	ScatterData_t& outData)
{
	outData = ScatterData_t();

	ScatterData_t parsed;
	if (!ParseScatterData(bytes, parsed))
	{
		return false;
	}

	outData = parsed;

	return true;
}

bool CScatterSerializer::LoadFromFile(
	const char* pPath,
	ScatterData_t& outData)
{
	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(
		CFixedString(pPath));
	if (bytes.Count() == 0)
	{
		Error("[CScatter] Failed to read scatter data %s\n", pPath);

		return false;
	}

	return Deserialize(bytes, outData);
}
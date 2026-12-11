//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/model/ModelSerializer.h"
#include "renderer/model/ModelData.h"
#include "utils/ByteStream.h"
#include <string.h>

static const uint32 s_FileMagic =
	uint32('M') |
	(uint32('O') << 8) |
	(uint32('D') << 16) |
	(uint32('L') << 24);
static const int32 s_FileHeaderSize = 96;
static const int32 s_SubMeshSize = 48;
static const int32 s_LodSize = 32;
static const uint32 s_MaxSubMeshVertices = 65536;

struct ModelHeader_t
{
	CVector3 m_Center;
	CVector3 m_Extent;
	float32 m_Radius;
	uint32 m_Magic;
	uint32 m_FileSize;
	uint32 m_Flags;
	uint32 m_VertexCount;
	uint32 m_IndexCount;
	uint32 m_SubMeshOffset;
	uint32 m_MaterialOffset;
	uint32 m_StringOffset;
	uint32 m_StringSize;
	uint32 m_VertexOffset;
	uint32 m_IndexOffset;
	uint16 m_Version;
	uint16 m_VertexLayout;
	uint16 m_VertexStride;
	uint16 m_SubMeshCount;
	uint16 m_MaterialCount;
	uint16 m_LodCount;
	uint32 m_LodOffset;
};

struct ModelFileLayout_t
{
	uint32 m_FileSize;
	uint32 m_SubMeshOffset;
	uint32 m_MaterialOffset;
	uint32 m_StringOffset;
	uint32 m_StringSize;
	uint32 m_VertexOffset;
	uint32 m_IndexOffset;
	uint32 m_LodOffset;
};

static uint64 AlignUp(uint64 value, uint32 alignment)
{
	return (value + alignment - 1) & ~uint64(alignment - 1);
}

static bool IsFinite(const CVector3& value)
{
	return IsFinite(value.m_X) && IsFinite(value.m_Y) && IsFinite(value.m_Z);
}

static bool HasPositiveExtent(const CVector3& value)
{
	return value.m_X >= 0.0f && value.m_Y >= 0.0f && value.m_Z >= 0.0f;
}

static bool ReadVector3(ByteReader_t& reader, CVector3& outValue)
{
	return reader.ReadFloat32(outValue.m_X) &&
		reader.ReadFloat32(outValue.m_Y) &&
		reader.ReadFloat32(outValue.m_Z);
}

static void WriteVector3(ByteWriter_t& writer, const CVector3& value)
{
	writer.WriteFloat32(value.m_X);
	writer.WriteFloat32(value.m_Y);
	writer.WriteFloat32(value.m_Z);
}

static bool ReadHeader(
	const CUtlVector<uint8>& bytes,
	ModelHeader_t& outHeader)
{
	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint16 reserved16;
	uint32 reserved32;

	if (!reader.ReadUint32(outHeader.m_Magic) ||
		!reader.ReadUint16(outHeader.m_Version) ||
		!reader.ReadUint16(reserved16) ||
		!reader.ReadUint32(outHeader.m_FileSize) ||
		!reader.ReadUint32(outHeader.m_Flags) ||
		!reader.ReadUint16(outHeader.m_VertexLayout) ||
		!reader.ReadUint16(outHeader.m_VertexStride) ||
		!reader.ReadUint32(outHeader.m_VertexCount) ||
		!reader.ReadUint32(outHeader.m_IndexCount) ||
		!reader.ReadUint16(outHeader.m_SubMeshCount) ||
		!reader.ReadUint16(outHeader.m_MaterialCount) ||
		!reader.ReadUint32(outHeader.m_SubMeshOffset) ||
		!reader.ReadUint32(outHeader.m_MaterialOffset) ||
		!reader.ReadUint32(outHeader.m_StringOffset) ||
		!reader.ReadUint32(outHeader.m_StringSize) ||
		!reader.ReadUint32(outHeader.m_VertexOffset) ||
		!reader.ReadUint32(outHeader.m_IndexOffset) ||
		!ReadVector3(reader, outHeader.m_Center) ||
		!ReadVector3(reader, outHeader.m_Extent) ||
		!reader.ReadFloat32(outHeader.m_Radius) ||
		!reader.ReadUint16(outHeader.m_LodCount) ||
		!reader.ReadUint16(reserved16) ||
		!reader.ReadUint32(outHeader.m_LodOffset) ||
		!reader.ReadUint32(reserved32))
	{
		return false;
	}

	return reader.m_Offset == s_FileHeaderSize;
}

static bool IsValidVertex(const ModelData_t& data, uint32 vertex)
{
	ByteReader_t reader = {
		data.m_Vertices.Base(),
		data.m_Vertices.Count(),
		int32(vertex * data.m_VertexStride)
	};
	float32 position[3];
	uint16 uv[2];

	for (int32 i = 0; i < 3; i++)
	{
		if (!reader.ReadFloat32(position[i]) || !IsFinite(position[i]))
		{
			return false;
		}
	}

	uint16 normal[4];
	for (int32 i = 0; i < 4; i++)
	{
		if (!reader.ReadUint16(normal[i]))
		{
			return false;
		}
	}

	for (int32 i = 0; i < 2; i++)
	{
		if (!reader.ReadUint16(uv[i]) || (uv[i] & 0x7c00) == 0x7c00)
		{
			return false;
		}
	}

	return true;
}

static bool IsValidModel(const ModelData_t& data)
{
	if (data.m_VertexLayout != ModelVertexLayout_t::Static ||
		data.m_VertexStride != s_ModelStaticStride ||
		data.m_Flags != 0 ||
		data.m_Vertices.Count() == 0 ||
		data.m_Vertices.Count() % data.m_VertexStride != 0 ||
		data.m_Indices.Count() == 0 || data.m_Indices.Count() % 2 != 0 ||
		data.GetIndexCount() % 3 != 0 ||
		data.m_SubMeshes.Count() == 0 || data.m_Materials.Count() == 0 ||
		data.m_SubMeshes.Count() > 65535 || data.m_Materials.Count() > 65535 ||
		!IsFinite(data.m_Center) || !IsFinite(data.m_Extent) ||
		!HasPositiveExtent(data.m_Extent) || !IsFinite(data.m_Radius) ||
		data.m_Radius < 0.0f)
	{
		return false;
	}

	const uint32 vertexCount = data.GetVertexCount();
	const uint32 indexCount = data.GetIndexCount();
	for (uint32 vertex = 0; vertex < vertexCount; vertex++)
	{
		if (!IsValidVertex(data, vertex))
		{
			return false;
		}
	}

	for (int32 i = 0; i < data.m_SubMeshes.Count(); i++)
	{
		const ModelSubMeshData_t& subMesh = data.m_SubMeshes[i];
		if (subMesh.m_IndexCount == 0 || subMesh.m_IndexCount % 3 != 0 ||
			subMesh.m_VertexCount == 0 ||
			subMesh.m_VertexCount > s_MaxSubMeshVertices ||
			uint64(subMesh.m_FirstIndex) + subMesh.m_IndexCount > indexCount ||
			uint64(subMesh.m_BaseVertex) + subMesh.m_VertexCount >
				vertexCount ||
			subMesh.m_Material >= data.m_Materials.Count() ||
			!IsFinite(subMesh.m_Center) || !IsFinite(subMesh.m_Extent) ||
			!HasPositiveExtent(subMesh.m_Extent))
		{
			return false;
		}

		for (uint32 j = 0; j < subMesh.m_IndexCount; j++)
		{
			const uint32 index = subMesh.m_FirstIndex + j;
			const uint8* pIndex = data.m_Indices.Base() + index * 2;
			const uint16 localVertex =
				uint16(pIndex[0]) | uint16(uint16(pIndex[1]) << 8);
			if (localVertex >= subMesh.m_VertexCount)
			{
				return false;
			}
		}
	}

	if (data.m_Lods.Count() == 0 || data.m_Lods.Count() > s_MaxModelLods)
	{
		return false;
	}

	uint32 nextSubMesh = 0;
	uint32 nextVertex = 0;
	uint32 nextIndex = 0;
	float32 previousScreenSize = 0.0f;
	for (int32 i = 0; i < data.m_Lods.Count(); i++)
	{
		const ModelLodData_t& lod = data.m_Lods[i];
		if (lod.m_FirstSubMesh != nextSubMesh ||
			lod.m_FirstVertex != nextVertex ||
			lod.m_FirstIndex != nextIndex ||
			lod.m_SubMeshCount == 0 || lod.m_VertexCount == 0 ||
			lod.m_IndexCount == 0 || lod.m_IndexCount % 3 != 0 ||
			!IsFinite(lod.m_ScreenSize) ||
			lod.m_ScreenSize <= 0.0f || lod.m_ScreenSize > 1.0f ||
			(i > 0 && lod.m_ScreenSize >= previousScreenSize) ||
			(i == 0 && lod.m_ScreenSize != 1.0f))
		{
			return false;
		}

		previousScreenSize = lod.m_ScreenSize;
		nextSubMesh += lod.m_SubMeshCount;
		nextVertex += lod.m_VertexCount;
		nextIndex += lod.m_IndexCount;
	}

	if (nextSubMesh != uint32(data.m_SubMeshes.Count()) ||
		nextVertex != vertexCount || nextIndex != indexCount)
	{
		return false;
	}

	int32 lodIndex = 0;
	for (int32 i = 0; i < data.m_SubMeshes.Count(); i++)
	{
		while (lodIndex + 1 < data.m_Lods.Count() &&
			uint32(i) >= data.m_Lods[lodIndex].m_FirstSubMesh +
				data.m_Lods[lodIndex].m_SubMeshCount)
		{
			lodIndex++;
		}

		const ModelLodData_t& lod = data.m_Lods[lodIndex];
		const ModelSubMeshData_t& subMesh = data.m_SubMeshes[i];
		if (uint32(i) < lod.m_FirstSubMesh ||
			uint32(i) >= lod.m_FirstSubMesh + lod.m_SubMeshCount ||
			subMesh.m_BaseVertex < lod.m_FirstVertex ||
			uint64(subMesh.m_BaseVertex) + subMesh.m_VertexCount >
				uint64(lod.m_FirstVertex) + lod.m_VertexCount ||
			subMesh.m_FirstIndex < lod.m_FirstIndex ||
			uint64(subMesh.m_FirstIndex) + subMesh.m_IndexCount >
				uint64(lod.m_FirstIndex) + lod.m_IndexCount)
		{
			return false;
		}
	}

	return true;
}

static bool BuildLayout(
	const ModelData_t& data,
	ModelFileLayout_t& outLayout)
{
	uint64 stringSize = 0;
	for (int32 i = 0; i < data.m_Materials.Count(); i++)
	{
		stringSize += data.m_Materials[i].Length() + 1;
	}

	const uint64 subMeshOffset = s_FileHeaderSize;
	const uint64 lodOffset = AlignUp(
		subMeshOffset + uint64(data.m_SubMeshes.Count()) * s_SubMeshSize,
		16);
	const uint64 materialOffset = AlignUp(
		lodOffset + uint64(data.m_Lods.Count()) * s_LodSize,
		16);
	const uint64 stringOffset = AlignUp(
		materialOffset + uint64(data.m_Materials.Count()) * 4,
		16);
	const uint64 vertexOffset = AlignUp(stringOffset + stringSize, 128);
	const uint64 indexOffset = AlignUp(
		vertexOffset + data.m_Vertices.Count(),
		128);
	const uint64 fileSize = indexOffset + data.m_Indices.Count();
	if (fileSize > 0x7fffffff)
	{
		return false;
	}

	outLayout.m_FileSize = uint32(fileSize);
	outLayout.m_SubMeshOffset = uint32(subMeshOffset);
	outLayout.m_LodOffset = uint32(lodOffset);
	outLayout.m_MaterialOffset = uint32(materialOffset);
	outLayout.m_StringOffset = uint32(stringOffset);
	outLayout.m_StringSize = uint32(stringSize);
	outLayout.m_VertexOffset = uint32(vertexOffset);
	outLayout.m_IndexOffset = uint32(indexOffset);

	return true;
}

static bool MatchesLayout(
	const ModelHeader_t& header,
	const ModelFileLayout_t& layout)
{
	return header.m_FileSize == layout.m_FileSize &&
		header.m_SubMeshOffset == layout.m_SubMeshOffset &&
		header.m_LodOffset == layout.m_LodOffset &&
		header.m_MaterialOffset == layout.m_MaterialOffset &&
		header.m_StringOffset == layout.m_StringOffset &&
		header.m_StringSize == layout.m_StringSize &&
		header.m_VertexOffset == layout.m_VertexOffset &&
		header.m_IndexOffset == layout.m_IndexOffset;
}

bool CModelSerializer::Serialize(
	const ModelData_t& data,
	CUtlVector<uint8>& outBytes)
{
	if (!IsValidModel(data))
	{
		return false;
	}

	ModelFileLayout_t layout;
	if (!BuildLayout(data, layout))
	{
		return false;
	}

	outBytes.SetCount(int32(layout.m_FileSize));
	ByteWriter_t writer = { outBytes.Base(), 0 };
	writer.WriteZeros(int32(layout.m_FileSize));
	writer.Seek(0);

	writer.WriteUint32(s_FileMagic);
	writer.WriteUint16(s_ModelVersion);
	writer.WriteUint16(0);
	writer.WriteUint32(layout.m_FileSize);
	writer.WriteUint32(data.m_Flags);
	writer.WriteUint16(data.m_VertexLayout);
	writer.WriteUint16(data.m_VertexStride);
	writer.WriteUint32(data.GetVertexCount());
	writer.WriteUint32(data.GetIndexCount());
	writer.WriteUint16(uint16(data.m_SubMeshes.Count()));
	writer.WriteUint16(uint16(data.m_Materials.Count()));
	writer.WriteUint32(layout.m_SubMeshOffset);
	writer.WriteUint32(layout.m_MaterialOffset);
	writer.WriteUint32(layout.m_StringOffset);
	writer.WriteUint32(layout.m_StringSize);
	writer.WriteUint32(layout.m_VertexOffset);
	writer.WriteUint32(layout.m_IndexOffset);
	WriteVector3(writer, data.m_Center);
	WriteVector3(writer, data.m_Extent);
	writer.WriteFloat32(data.m_Radius);
	writer.WriteUint16(uint16(data.m_Lods.Count()));
	writer.WriteUint16(0);
	writer.WriteUint32(layout.m_LodOffset);
	writer.WriteUint32(0);

	writer.Seek(int32(layout.m_SubMeshOffset));
	for (int32 i = 0; i < data.m_SubMeshes.Count(); i++)
	{
		const ModelSubMeshData_t& subMesh = data.m_SubMeshes[i];
		writer.WriteUint32(subMesh.m_FirstIndex);
		writer.WriteUint32(subMesh.m_IndexCount);
		writer.WriteUint32(subMesh.m_BaseVertex);
		writer.WriteUint32(subMesh.m_VertexCount);
		writer.WriteUint16(subMesh.m_Material);
		writer.WriteUint16(0);
		WriteVector3(writer, subMesh.m_Center);
		WriteVector3(writer, subMesh.m_Extent);
		writer.WriteUint32(0);
	}

	writer.Seek(int32(layout.m_LodOffset));
	for (int32 i = 0; i < data.m_Lods.Count(); i++)
	{
		const ModelLodData_t& lod = data.m_Lods[i];
		writer.WriteUint32(lod.m_FirstSubMesh);
		writer.WriteUint32(lod.m_SubMeshCount);
		writer.WriteUint32(lod.m_FirstVertex);
		writer.WriteUint32(lod.m_VertexCount);
		writer.WriteUint32(lod.m_FirstIndex);
		writer.WriteUint32(lod.m_IndexCount);
		writer.WriteFloat32(lod.m_ScreenSize);
		writer.WriteUint32(0);
	}

	uint32 nameOffset = layout.m_StringOffset;
	for (int32 i = 0; i < data.m_Materials.Count(); i++)
	{
		const CFixedString& name = data.m_Materials[i];
		writer.Seek(int32(layout.m_MaterialOffset + i * 4));
		writer.WriteUint32(nameOffset);
		writer.Seek(int32(nameOffset));
		writer.WriteBytes(name.c_str(), int32(name.Length() + 1));
		nameOffset += uint32(name.Length() + 1);
	}

	writer.Seek(int32(layout.m_VertexOffset));
	writer.WriteBytes(data.m_Vertices.Base(), data.m_Vertices.Count());
	writer.Seek(int32(layout.m_IndexOffset));
	writer.WriteBytes(data.m_Indices.Base(), data.m_Indices.Count());

	return true;
}

static bool ParseModel(
	const CUtlVector<uint8>& bytes,
	ModelData_t& outData)
{
	ModelHeader_t header;
	if (!ReadHeader(bytes, header) || header.m_Magic != s_FileMagic ||
		header.m_Version != s_ModelVersion ||
		header.m_FileSize != uint32(bytes.Count()) ||
		header.m_VertexLayout != ModelVertexLayout_t::Static ||
		header.m_VertexStride != s_ModelStaticStride ||
		header.m_VertexCount == 0 || header.m_IndexCount == 0 ||
		header.m_SubMeshCount == 0 || header.m_MaterialCount == 0 ||
		header.m_LodCount == 0 ||
		header.m_LodCount > uint16(s_MaxModelLods))
	{
		return false;
	}

	const uint64 vertexBytes =
		uint64(header.m_VertexCount) * header.m_VertexStride;
	const uint64 indexBytes = uint64(header.m_IndexCount) * 2;
	const uint64 subMeshBytes = uint64(header.m_SubMeshCount) * s_SubMeshSize;
	const uint64 lodBytes = uint64(header.m_LodCount) * s_LodSize;
	const uint64 materialBytes = uint64(header.m_MaterialCount) * 4;
	const uint64 fileSize = header.m_FileSize;
	if (vertexBytes > 0x7fffffff || indexBytes > 0x7fffffff ||
		header.m_StringSize > 0x7fffffff ||
		header.m_SubMeshOffset > 0x7fffffff ||
		header.m_MaterialOffset > 0x7fffffff ||
		header.m_StringOffset > 0x7fffffff ||
		header.m_VertexOffset > 0x7fffffff ||
		header.m_IndexOffset > 0x7fffffff ||
		header.m_LodOffset > 0x7fffffff ||
		header.m_SubMeshOffset + subMeshBytes > fileSize ||
		header.m_LodOffset + lodBytes > fileSize ||
		header.m_MaterialOffset + materialBytes > fileSize ||
		header.m_StringOffset + header.m_StringSize > fileSize ||
		header.m_VertexOffset + vertexBytes > fileSize ||
		header.m_IndexOffset + indexBytes > fileSize)
	{
		return false;
	}

	outData.m_Flags = header.m_Flags;
	outData.m_VertexLayout = header.m_VertexLayout;
	outData.m_VertexStride = header.m_VertexStride;
	outData.m_Lods.SetCount(header.m_LodCount);
	outData.m_Center = header.m_Center;
	outData.m_Extent = header.m_Extent;
	outData.m_Radius = header.m_Radius;
	outData.m_SubMeshes.SetCount(header.m_SubMeshCount);
	outData.m_Materials.SetCount(header.m_MaterialCount);

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	if (!reader.Seek(int32(header.m_SubMeshOffset)))
	{
		return false;
	}

	for (int32 i = 0; i < outData.m_SubMeshes.Count(); i++)
	{
		ModelSubMeshData_t& subMesh = outData.m_SubMeshes[i];
		uint16 reserved16;
		uint32 reserved32;
		if (!reader.ReadUint32(subMesh.m_FirstIndex) ||
			!reader.ReadUint32(subMesh.m_IndexCount) ||
			!reader.ReadUint32(subMesh.m_BaseVertex) ||
			!reader.ReadUint32(subMesh.m_VertexCount) ||
			!reader.ReadUint16(subMesh.m_Material) ||
			!reader.ReadUint16(reserved16) ||
			!ReadVector3(reader, subMesh.m_Center) ||
			!ReadVector3(reader, subMesh.m_Extent) ||
			!reader.ReadUint32(reserved32))
		{
			return false;
		}
	}

	if (!reader.Seek(int32(header.m_LodOffset)))
	{
		return false;
	}

	for (int32 i = 0; i < outData.m_Lods.Count(); i++)
	{
		ModelLodData_t& lod = outData.m_Lods[i];
		uint32 reserved32;
		if (!reader.ReadUint32(lod.m_FirstSubMesh) ||
			!reader.ReadUint32(lod.m_SubMeshCount) ||
			!reader.ReadUint32(lod.m_FirstVertex) ||
			!reader.ReadUint32(lod.m_VertexCount) ||
			!reader.ReadUint32(lod.m_FirstIndex) ||
			!reader.ReadUint32(lod.m_IndexCount) ||
			!reader.ReadFloat32(lod.m_ScreenSize) ||
			!reader.ReadUint32(reserved32))
		{
			return false;
		}
	}

	CUtlVector<uint32> materialOffsets;
	materialOffsets.SetCount(header.m_MaterialCount);
	if (!reader.Seek(int32(header.m_MaterialOffset)))
	{
		return false;
	}

	for (int32 i = 0; i < materialOffsets.Count(); i++)
	{
		if (!reader.ReadUint32(materialOffsets[i]))
		{
			return false;
		}
	}

	CUtlVector<uint8> strings;
	strings.SetCount(int32(header.m_StringSize));
	if (!reader.Seek(int32(header.m_StringOffset)) ||
		!reader.ReadBytes(strings.Base(), strings.Count()))
	{
		return false;
	}

	for (int32 i = 0; i < materialOffsets.Count(); i++)
	{
		if (materialOffsets[i] < header.m_StringOffset)
		{
			return false;
		}

		const uint32 relative = materialOffsets[i] - header.m_StringOffset;
		if (relative >= header.m_StringSize ||
			(relative > 0 && strings[relative - 1] != 0))
		{
			return false;
		}

		uint32 end = relative;
		while (end < header.m_StringSize && strings[end] != 0)
		{
			end++;
		}
		if (end == header.m_StringSize)
		{
			return false;
		}

		outData.m_Materials[i] = reinterpret_cast<const char*>(
			strings.Base() + relative);
	}

	outData.m_Vertices.SetCount(int32(vertexBytes));
	if (!reader.Seek(int32(header.m_VertexOffset)) ||
		!reader.ReadBytes(
			outData.m_Vertices.Base(),
			outData.m_Vertices.Count()))
	{
		return false;
	}

	outData.m_Indices.SetCount(int32(indexBytes));
	if (!reader.Seek(int32(header.m_IndexOffset)) ||
		!reader.ReadBytes(
			outData.m_Indices.Base(),
			outData.m_Indices.Count()))
	{
		return false;
	}

	ModelFileLayout_t layout;
	if (!BuildLayout(outData, layout) || !MatchesLayout(header, layout) ||
		!IsValidModel(outData))
	{
		return false;
	}

	return true;
}

bool CModelSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	ModelData_t& outData)
{
	outData = ModelData_t();
	if (!ParseModel(bytes, outData))
	{
		outData = ModelData_t();

		return false;
	}

	return true;
}
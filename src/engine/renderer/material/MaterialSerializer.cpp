//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/material/MaterialSerializer.h"
#include "renderer/material/MaterialData.h"
#include "renderer/model/ModelData.h"
#include "utils/ByteStream.h"
#include "dbg.h"
#include <string.h>

static const int32 s_MaterialHeaderSize = 11;
static const uint32 s_FileMagic =
	uint32('M') |
	(uint32('A') << 8) |
	(uint32('T') << 16) |
	(uint32('L') << 24);

static bool IsValidString(const CFixedString& value)
{
	const uint64 length = value.Length();
	if (length == 0 || length > uint64(s_MaterialMaxStringLength))
	{
		return false;
	}

	return strlen(value.c_str()) == size_t(length);
}

static bool IsValidQueue(uint8 queue)
{
	return queue == RenderQueue_t::Background ||
		queue == RenderQueue_t::Opaque ||
		queue == RenderQueue_t::Cutoff ||
		queue == RenderQueue_t::Transparent ||
		queue == RenderQueue_t::Overlay;
}

static bool IsValidCull(uint8 cull)
{
	return cull == uint8(CullMode_t::None) ||
		cull == uint8(CullMode_t::Back) ||
		cull == uint8(CullMode_t::Front);
}

static bool IsValidFlags(uint8 flags)
{
	return (flags & ~uint8(MaterialFlags_t::Additive)) == 0;
}

static bool IsValidPropertyType(uint8 type)
{
	return type == MaterialPropertyType_t::Float ||
		type == MaterialPropertyType_t::Vector;
}

static bool IsValidTextureSlot(uint8 slot)
{
	return slot < s_MaterialMaxTextureSlots;
}

static bool IsValidProperty(const MaterialPropertyData_t& property)
{
	if (!IsValidString(property.m_Name) ||
		!IsValidPropertyType(property.m_Type))
	{
		return false;
	}

	for (int32 i = 0; i < 4; i++)
	{
		if (!IsFinite(property.m_Value[i]))
		{
			return false;
		}
	}

	if (property.m_Type == MaterialPropertyType_t::Float)
	{
		return property.m_Value[1] == 0.0f &&
			property.m_Value[2] == 0.0f &&
			property.m_Value[3] == 0.0f;
	}

	return true;
}

static bool IsValidTexture(const MaterialTextureData_t& texture)
{
	return IsValidString(texture.m_Path) &&
		IsValidTextureSlot(texture.m_Slot);
}

static bool IsValidMaterial(const MaterialData_t& data)
{
	if (!IsValidString(data.m_Shader) ||
		!IsValidQueue(data.m_Queue) ||
		!IsValidCull(data.m_Cull) ||
		!IsValidFlags(data.m_Flags) ||
		data.m_Properties.Count() > s_MaterialMaxProperties ||
		data.m_Textures.Count() > s_MaterialMaxTextures)
	{
		return false;
	}

	for (int32 i = 0; i < data.m_Properties.Count(); i++)
	{
		if (!IsValidProperty(data.m_Properties[i]))
		{
			return false;
		}

		for (int32 j = 0; j < i; j++)
		{
			if (data.m_Properties[i].m_Name == data.m_Properties[j].m_Name)
			{
				return false;
			}
		}
	}

	for (int32 i = 0; i < data.m_Textures.Count(); i++)
	{
		if (!IsValidTexture(data.m_Textures[i]))
		{
			return false;
		}

		for (int32 j = 0; j < i; j++)
		{
			if (data.m_Textures[i].m_Slot == data.m_Textures[j].m_Slot)
			{
				return false;
			}
		}
	}

	return true;
}

static bool BuildFileSize(const MaterialData_t& data, uint32& outSize)
{
	uint64 size = uint64(s_MaterialHeaderSize) + 1 +
		data.m_Shader.Length();
	for (int32 i = 0; i < data.m_Properties.Count(); i++)
	{
		size += 2 + data.m_Properties[i].m_Name.Length() + 16;
	}

	for (int32 i = 0; i < data.m_Textures.Count(); i++)
	{
		size += 2 + data.m_Textures[i].m_Path.Length();
	}

	if (size > 0x7fffffff)
	{
		return false;
	}

	outSize = uint32(size);

	return true;
}

static bool ReadString(ByteReader_t& reader, CFixedString& outString)
{
	uint8 length;
	if (!reader.ReadBytes(&length, 1) || length == 0)
	{
		return false;
	}

	if (!reader.CanRead(int32(length)))
	{
		return false;
	}

	const char* pString =
		reinterpret_cast<const char*>(
			reader.m_pData + reader.m_Offset);
	for (int32 i = 0; i < int32(length); i++)
	{
		if (pString[i] == 0)
		{
			return false;
		}
	}

	if (!reader.Seek(reader.m_Offset + int32(length)))
	{
		return false;
	}

	outString.Assign(pString, size_t(length));

	return true;
}

static void WriteString(ByteWriter_t& writer, const CFixedString& value)
{
	const uint8 length = uint8(value.Length());
	writer.WriteBytes(&length, 1);
	writer.WriteBytes(value.c_str(), int32(length));
}

static bool ReadProperty(
	ByteReader_t& reader,
	MaterialPropertyData_t& outProperty)
{
	uint8 type;
	if (!reader.ReadBytes(&type, 1) ||
		!ReadString(reader, outProperty.m_Name))
	{
		return false;
	}

	outProperty.m_Type = type;
	for (int32 i = 0; i < 4; i++)
	{
		if (!reader.ReadFloat32(outProperty.m_Value[i]))
		{
			return false;
		}
	}

	return true;
}

static bool ReadTexture(
	ByteReader_t& reader,
	MaterialTextureData_t& outTexture)
{
	uint8 slot;
	if (!reader.ReadBytes(&slot, 1) ||
		!ReadString(reader, outTexture.m_Path))
	{
		return false;
	}

	outTexture.m_Slot = slot;

	return true;
}

static bool ParseMaterial(
	const CUtlVector<uint8>& bytes,
	MaterialData_t& outData)
{
	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic;
	uint16 version;
	uint8 queue;
	uint8 flags;
	uint8 cull;
	uint8 propertyCount;
	uint8 textureCount;
	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint16(version) ||
		!reader.ReadBytes(&queue, 1) ||
		!reader.ReadBytes(&flags, 1) ||
		!reader.ReadBytes(&cull, 1) ||
		!reader.ReadBytes(&propertyCount, 1) ||
		!reader.ReadBytes(&textureCount, 1))
	{
		Error(
			"[CMaterialSerializer] field \"header\": expected at "
			"least %d bytes, got %d\n",
			s_MaterialHeaderSize,
			bytes.Count());

		return false;
	}

	outData.m_Queue = queue;
	outData.m_Flags = flags;
	outData.m_Cull = cull;
	if (magic != s_FileMagic || version != s_MaterialVersion ||
		propertyCount > s_MaterialMaxProperties ||
		textureCount > s_MaterialMaxTextures ||
		!ReadString(reader, outData.m_Shader))
	{
		Error(
			"[CMaterialSerializer] field \"magic\": expected "
			"0x%08x, got 0x%08x; field \"version\": expected %u, "
			"got %u; field \"propertyCount\": expected at most "
			"%d, got %u; field \"textureCount\": expected at "
			"most %d, got %u; field \"shader\": expected a "
			"non-empty string\n",
			s_FileMagic,
			magic,
			static_cast<unsigned int>(s_MaterialVersion),
			static_cast<unsigned int>(version),
			s_MaterialMaxProperties,
			static_cast<unsigned int>(propertyCount),
			s_MaterialMaxTextures,
			static_cast<unsigned int>(textureCount));

		return false;
	}

	outData.m_Properties.SetCount(propertyCount);
	for (int32 i = 0; i < outData.m_Properties.Count(); i++)
	{
		if (!ReadProperty(reader, outData.m_Properties[i]))
		{
			return false;
		}
	}

	outData.m_Textures.SetCount(textureCount);
	for (int32 i = 0; i < outData.m_Textures.Count(); i++)
	{
		if (!ReadTexture(reader, outData.m_Textures[i]))
		{
			return false;
		}
	}

	return reader.m_Offset == bytes.Count() && IsValidMaterial(outData);
}

bool CMaterialSerializer::Serialize(
	const MaterialData_t& data,
	CUtlVector<uint8>& outBytes)
{
	if (!IsValidMaterial(data))
	{
		return false;
	}

	uint32 fileSize;
	if (!BuildFileSize(data, fileSize))
	{
		return false;
	}

	outBytes.SetCount(int32(fileSize));
	ByteWriter_t writer = { outBytes.Base(), 0 };
	writer.WriteZeros(int32(fileSize));
	writer.Seek(0);

	writer.WriteUint32(s_FileMagic);
	writer.WriteUint16(s_MaterialVersion);
	writer.WriteBytes(&data.m_Queue, 1);
	writer.WriteBytes(&data.m_Flags, 1);
	writer.WriteBytes(&data.m_Cull, 1);
	const uint8 propertyCount = uint8(data.m_Properties.Count());
	const uint8 textureCount = uint8(data.m_Textures.Count());
	writer.WriteBytes(&propertyCount, 1);
	writer.WriteBytes(&textureCount, 1);
	WriteString(writer, data.m_Shader);

	for (int32 i = 0; i < data.m_Properties.Count(); i++)
	{
		const MaterialPropertyData_t& property = data.m_Properties[i];
		writer.WriteBytes(&property.m_Type, 1);
		WriteString(writer, property.m_Name);
		for (int32 j = 0; j < 4; j++)
		{
			writer.WriteFloat32(property.m_Value[j]);
		}
	}

	for (int32 i = 0; i < data.m_Textures.Count(); i++)
	{
		const MaterialTextureData_t& texture = data.m_Textures[i];
		writer.WriteBytes(&texture.m_Slot, 1);
		WriteString(writer, texture.m_Path);
	}

	return true;
}

bool CMaterialSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	MaterialData_t& outData)
{
	outData = MaterialData_t();

	MaterialData_t parsed;
	if (!ParseMaterial(bytes, parsed))
	{
		return false;
	}

	outData = parsed;

	return true;
}
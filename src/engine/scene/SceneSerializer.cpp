//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/SceneSerializer.h"
#include "renderer/model/ModelData.h"
#include "utils/ByteStream.h"
#include "dbg.h"
#include <float.h>
#include <string.h>

static const uint32 s_FileMagic =
	uint32('S') |
	(uint32('C') << 8) |
	(uint32('N') << 16) |
	(uint32('E') << 24);
static const int32 s_HeaderSize = 28;
static const int32 s_MinimumEntitySize = 8;
static const int32 s_MinimumComponentSize = 5;
static const int32 s_MinimumPropertySize = 4;

static int32 RemainingBytes(const ByteReader_t& reader)
{
	return reader.m_Size - reader.m_Offset;
}

static bool ReadFloat32(ByteReader_t& reader, float32& outValue)
{
	return reader.ReadFloat32(outValue) && IsFinite(outValue);
}

static bool IsFinite(float64 value)
{
	return value == value && value <= DBL_MAX && value >= -DBL_MAX;
}

static bool ReadFloat64(ByteReader_t& reader, float64& outValue)
{
	return reader.ReadFloat64(outValue) && IsFinite(outValue);
}

static bool ReadGUID(ByteReader_t& reader, AssetGUID_t& outGUID)
{
	return reader.ReadBytes(
		outGUID.m_Data,
		int32(sizeof(outGUID.m_Data)));
}

static bool ReadString16(
	ByteReader_t& reader,
	CFixedString& outString,
	bool allowEmpty)
{
	uint16 length = 0;
	if (!reader.ReadUint16(length))
	{
		return false;
	}

	if (length == 0)
	{
		if (!allowEmpty)
		{
			return false;
		}

		outString = "";

		return true;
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

static bool ReadScalarPayload(
	ByteReader_t& reader,
	SceneValueElement_t& element)
{
	switch (element.m_Type)
	{
		case SceneValueType_t::Null:
			return true;
		case SceneValueType_t::Bool:
		{
			uint8 value = 0;
			if (!reader.ReadBytes(&value, 1) || value > 1)
			{
				return false;
			}

			element.m_Bool = value != 0;

			return true;
		}
		case SceneValueType_t::Int:
			return reader.ReadInt32(element.m_Int);
		case SceneValueType_t::Float:
			return ReadFloat64(reader, element.m_Float);
		case SceneValueType_t::String:
			return ReadString16(reader, element.m_String, true);
	}

	return false;
}

static bool ReadValueElement(
	ByteReader_t& reader,
	SceneValueElement_t& outElement)
{
	uint8 kind = 0;
	if (!reader.ReadBytes(&kind, 1) ||
		kind > uint8(SceneValueType_t::String))
	{
		return false;
	}

	outElement = SceneValueElement_t();
	outElement.m_Type = SceneValueType_t::Enum(kind);

	return ReadScalarPayload(reader, outElement);
}

static bool ReadPropertyValue(
	ByteReader_t& reader,
	SceneValue_t& outValue)
{
	uint8 kind = 0;
	if (!reader.ReadBytes(&kind, 1) ||
		kind > uint8(SceneValueType_t::Array))
	{
		return false;
	}

	outValue = SceneValue_t();
	outValue.m_Type = SceneValueType_t::Enum(kind);
	if (outValue.m_Type != SceneValueType_t::Array)
	{
		return ReadScalarPayload(reader, outValue);
	}

	uint16 count = 0;
	if (!reader.ReadUint16(count) ||
		count > s_MaxSceneArrayCount ||
		int32(count) > RemainingBytes(reader))
	{
		return false;
	}

	outValue.m_Elements.SetCount(int32(count));
	for (int32 i = 0; i < outValue.m_Elements.Count(); i++)
	{
		if (!ReadValueElement(reader, outValue.m_Elements[i]))
		{
			return false;
		}
	}

	return true;
}

static bool ParseScene(
	const CUtlVector<uint8>& bytes,
	SceneData_t& outScene)
{
	if (bytes.Count() < s_HeaderSize)
	{
		Error(
			"[CSceneSerializer] field \"header\": expected at "
			"least %d bytes, got %d\n",
			s_HeaderSize,
			bytes.Count());

		return false;
	}

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic = 0;
	uint32 version = 0;
	uint32 entityCount = 0;
	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint32(version) ||
		!reader.ReadUint32(entityCount) ||
		!ReadGUID(reader, outScene.m_SkyboxGUID))
	{
		Error(
			"[CSceneSerializer] field \"header\": "
			"truncated header\n");

		return false;
	}

	if (magic != s_FileMagic ||
		version != s_SceneVersion ||
		entityCount >
			uint32(bytes.Count() - s_HeaderSize) /
				uint32(s_MinimumEntitySize))
	{
		Error(
			"[CSceneSerializer] field \"magic\": expected "
			"0x%08x, got 0x%08x; field \"version\": expected "
			"%u, got %u; field \"entityCount\": got %u for "
			"%d bytes\n",
			s_FileMagic,
			magic,
			s_SceneVersion,
			version,
			entityCount,
			bytes.Count());

		return false;
	}

	outScene.m_Entities.SetCount(int32(entityCount));

	for (int32 i = 0; i < outScene.m_Entities.Count(); i++)
	{
		SceneEntityData_t& entity = outScene.m_Entities[i];
		if (!ReadString16(reader, entity.m_Name, true))
		{
			Error(
				"[CSceneSerializer] field \"entityName\": "
				"entity %d has an invalid name\n",
				i);

			return false;
		}

		int32 parentIndex = 0;
		uint16 componentCount = 0;
		if (!reader.ReadInt32(parentIndex) ||
			!reader.ReadUint16(componentCount))
		{
			Error(
				"[CSceneSerializer] field \"entityHeader\": "
				"entity %d has a truncated header\n",
				i);

			return false;
		}

		if (parentIndex < -1 ||
			parentIndex >= outScene.m_Entities.Count() ||
			parentIndex == i)
		{
			Error(
				"[CSceneSerializer] field \"parentIndex\": "
				"entity %d got %d\n",
				i,
				parentIndex);

			return false;
		}

		entity.m_ParentIndex = parentIndex;
		if (componentCount > 0 &&
			int32(componentCount) >
				RemainingBytes(reader) / s_MinimumComponentSize)
		{
			Error(
				"[CSceneSerializer] field \"componentCount\": "
				"entity %d got %u\n",
				i,
				componentCount);

			return false;
		}

		entity.m_Components.SetCount(int32(componentCount));
		for (int32 c = 0; c < entity.m_Components.Count(); c++)
		{
			SceneComponentData_t& component =
				entity.m_Components[c];
			if (!ReadString16(reader, component.m_TypeName, false))
			{
				Error(
					"[CSceneSerializer] field \"componentType\": "
					"entity %d component %d has an invalid "
					"type name\n",
					i,
					c);

				return false;
			}

			uint16 propertyCount = 0;
			if (!reader.ReadUint16(propertyCount))
			{
				Error(
					"[CSceneSerializer] field \"propertyCount\": "
					"entity %d component %d has a truncated "
					"property count\n",
					i,
					c);

				return false;
			}

			if (propertyCount > 0 &&
				int32(propertyCount) >
					RemainingBytes(reader) / s_MinimumPropertySize)
			{
				Error(
					"[CSceneSerializer] field \"propertyCount\": "
					"entity %d component %d got %u\n",
					i,
					c,
					propertyCount);

				return false;
			}

			component.m_Properties.SetCount(int32(propertyCount));
			for (int32 p = 0;
				p < component.m_Properties.Count();
				p++)
			{
				ScenePropertyData_t& property =
					component.m_Properties[p];
				if (!ReadString16(reader, property.m_Name, false) ||
					!ReadPropertyValue(reader, property.m_Value))
				{
					Error(
						"[CSceneSerializer] field \"property\": "
						"entity %d component %d property %d is "
						"invalid\n",
						i,
						c,
						p);

					return false;
				}
			}
		}
	}

	uint8 hasFog = 0;
	if (!reader.ReadBytes(&hasFog, 1) || hasFog > 1)
	{
		Error(
			"[CSceneSerializer] field \"hasFog\": "
			"missing or invalid fog flag\n");

		return false;
	}

	outScene.m_HasFog = hasFog != 0;
	if (outScene.m_HasFog)
	{
		SceneFog_t& fog = outScene.m_Fog;
		if (!ReadFloat32(reader, fog.m_R) ||
			!ReadFloat32(reader, fog.m_G) ||
			!ReadFloat32(reader, fog.m_B) ||
			!ReadFloat32(reader, fog.m_Density) ||
			!ReadFloat32(reader, fog.m_HeightFalloff) ||
			!ReadFloat32(reader, fog.m_Height) ||
			!ReadFloat32(reader, fog.m_StartDistance) ||
			!ReadFloat32(reader, fog.m_MaxOpacity) ||
			fog.m_Density < 0.0f ||
			fog.m_HeightFalloff < 0.0f ||
			fog.m_StartDistance < 0.0f ||
			fog.m_MaxOpacity < 0.0f ||
			fog.m_MaxOpacity > 1.0f)
		{
			Error(
				"[CSceneSerializer] field \"fog\": "
				"invalid fog values\n");

			return false;
		}
	}

	uint8 hasWind = 0;
	if (!reader.ReadBytes(&hasWind, 1) || hasWind > 1)
	{
		Error(
			"[CSceneSerializer] field \"hasWind\": "
			"missing or invalid wind flag\n");

		return false;
	}

	outScene.m_HasWind = hasWind != 0;
	if (outScene.m_HasWind)
	{
		SceneWind_t& wind = outScene.m_Wind;
		if (!ReadFloat32(reader, wind.m_DirectionX) ||
			!ReadFloat32(reader, wind.m_DirectionZ) ||
			!ReadFloat32(reader, wind.m_Strength) ||
			!ReadFloat32(reader, wind.m_Speed) ||
			wind.m_DirectionX * wind.m_DirectionX +
				wind.m_DirectionZ * wind.m_DirectionZ <=
				0.0f ||
			wind.m_Strength < 0.0f ||
			wind.m_Speed < 0.0f)
		{
			Error(
				"[CSceneSerializer] field \"wind\": "
				"invalid wind values\n");

			return false;
		}
	}

	if (reader.m_Offset != bytes.Count() ||
		outScene.HasParentCycle())
	{
		Error(
			"[CSceneSerializer] field \"data\": "
			"trailing bytes or parent cycle at offset %d "
			"of %d\n",
			reader.m_Offset,
			bytes.Count());

		return false;
	}

	return true;
}

static bool IsValidString16(const CFixedString& value, bool allowEmpty)
{
	const uint64 length = value.Length();
	if ((!allowEmpty && length == 0) || length > 65535)
	{
		return false;
	}

	return strlen(value.c_str()) == size_t(length);
}

static bool IsValidElement(const SceneValueElement_t& element)
{
	switch (element.m_Type)
	{
		case SceneValueType_t::Null:
		case SceneValueType_t::Bool:
		case SceneValueType_t::Int:
			return true;
		case SceneValueType_t::Float:
			return IsFinite(element.m_Float);
		case SceneValueType_t::String:
			return IsValidString16(element.m_String, true);
		case SceneValueType_t::Array:
			return false;
	}

	return false;
}

static bool IsValidValue(const SceneValue_t& value)
{
	if (value.m_Type != SceneValueType_t::Array)
	{
		return IsValidElement(value);
	}

	if (value.m_Elements.Count() > int32(s_MaxSceneArrayCount))
	{
		return false;
	}

	for (int32 i = 0; i < value.m_Elements.Count(); i++)
	{
		if (!IsValidElement(value.m_Elements[i]))
		{
			return false;
		}
	}

	return true;
}

static bool IsValidScene(const SceneData_t& data)
{
	const int32 entityCount = data.m_Entities.Count();
	for (int32 i = 0; i < entityCount; i++)
	{
		const SceneEntityData_t& entity = data.m_Entities[i];
		if (!IsValidString16(entity.m_Name, true) ||
			entity.m_ParentIndex < -1 ||
			entity.m_ParentIndex >= entityCount ||
			entity.m_ParentIndex == i ||
			entity.m_Components.Count() > 65535)
		{
			return false;
		}

		for (int32 c = 0; c < entity.m_Components.Count(); c++)
		{
			const SceneComponentData_t& component =
				entity.m_Components[c];
			if (!IsValidString16(component.m_TypeName, false) ||
				component.m_Properties.Count() > 65535)
			{
				return false;
			}

			for (int32 p = 0; p < component.m_Properties.Count(); p++)
			{
				const ScenePropertyData_t& property =
					component.m_Properties[p];
				if (!IsValidString16(property.m_Name, false) ||
					!IsValidValue(property.m_Value))
				{
					return false;
				}
			}
		}
	}

	if (data.m_HasFog)
	{
		const SceneFog_t& fog = data.m_Fog;
		if (!IsFinite(fog.m_R) ||
			!IsFinite(fog.m_G) ||
			!IsFinite(fog.m_B) ||
			!IsFinite(fog.m_Density) ||
			!IsFinite(fog.m_HeightFalloff) ||
			!IsFinite(fog.m_Height) ||
			!IsFinite(fog.m_StartDistance) ||
			!IsFinite(fog.m_MaxOpacity) ||
			fog.m_Density < 0.0f ||
			fog.m_HeightFalloff < 0.0f ||
			fog.m_StartDistance < 0.0f ||
			fog.m_MaxOpacity < 0.0f ||
			fog.m_MaxOpacity > 1.0f)
		{
			return false;
		}
	}

	if (data.m_HasWind)
	{
		const SceneWind_t& wind = data.m_Wind;
		if (!IsFinite(wind.m_DirectionX) ||
			!IsFinite(wind.m_DirectionZ) ||
			!IsFinite(wind.m_Strength) ||
			!IsFinite(wind.m_Speed) ||
			wind.m_DirectionX * wind.m_DirectionX +
				wind.m_DirectionZ * wind.m_DirectionZ <=
				0.0f ||
			wind.m_Strength < 0.0f ||
			wind.m_Speed < 0.0f)
		{
			return false;
		}
	}

	return !data.HasParentCycle();
}

static uint32 ElementSize(const SceneValueElement_t& element)
{
	switch (element.m_Type)
	{
		case SceneValueType_t::Null:
			return 1;
		case SceneValueType_t::Bool:
			return 2;
		case SceneValueType_t::Int:
			return 5;
		case SceneValueType_t::Float:
			return 9;
		case SceneValueType_t::String:
			return 3 + uint32(element.m_String.Length());
		case SceneValueType_t::Array:
			return 0;
	}

	return 0;
}

static uint32 ValueSize(const SceneValue_t& value)
{
	if (value.m_Type != SceneValueType_t::Array)
	{
		return ElementSize(value);
	}

	uint32 size = 3;
	for (int32 i = 0; i < value.m_Elements.Count(); i++)
	{
		size += ElementSize(value.m_Elements[i]);
	}

	return size;
}

static bool BuildFileSize(const SceneData_t& data, uint32& outSize)
{
	uint64 size = uint64(s_HeaderSize);
	for (int32 i = 0; i < data.m_Entities.Count(); i++)
	{
		const SceneEntityData_t& entity = data.m_Entities[i];
		size += 2 + entity.m_Name.Length() + 4 + 2;
		for (int32 c = 0; c < entity.m_Components.Count(); c++)
		{
			const SceneComponentData_t& component =
				entity.m_Components[c];
			size += 2 + component.m_TypeName.Length() + 2;
			for (int32 p = 0; p < component.m_Properties.Count(); p++)
			{
				const ScenePropertyData_t& property =
					component.m_Properties[p];
				size += 2 + property.m_Name.Length() +
					ValueSize(property.m_Value);
			}
		}
	}

	size += 1;
	if (data.m_HasFog)
	{
		size += 32;
	}

	size += 1;
	if (data.m_HasWind)
	{
		size += 16;
	}

	if (size > 0x7fffffff)
	{
		return false;
	}

	outSize = uint32(size);

	return true;
}

static void WriteString16(ByteWriter_t& writer, const CFixedString& value)
{
	const uint16 length = uint16(value.Length());
	writer.WriteUint16(length);
	writer.WriteBytes(value.c_str(), int32(length));
}

static void WriteGUID(ByteWriter_t& writer, const AssetGUID_t& guid)
{
	writer.WriteBytes(guid.m_Data, int32(sizeof(guid.m_Data)));
}

static void WriteValueElement(
	ByteWriter_t& writer,
	const SceneValueElement_t& element)
{
	const uint8 kind = uint8(element.m_Type);
	writer.WriteBytes(&kind, 1);
	switch (element.m_Type)
	{
		case SceneValueType_t::Null:
			break;
		case SceneValueType_t::Bool:
		{
			const uint8 boolValue = element.m_Bool ? 1 : 0;
			writer.WriteBytes(&boolValue, 1);

			break;
		}
		case SceneValueType_t::Int:
			writer.WriteUint32(uint32(element.m_Int));

			break;
		case SceneValueType_t::Float:
			writer.WriteFloat64(element.m_Float);

			break;
		case SceneValueType_t::String:
			WriteString16(writer, element.m_String);

			break;
		case SceneValueType_t::Array:
			break;
	}
}

static void WritePropertyValue(
	ByteWriter_t& writer,
	const SceneValue_t& value)
{
	if (value.m_Type != SceneValueType_t::Array)
	{
		WriteValueElement(writer, value);

		return;
	}

	const uint8 kind = uint8(value.m_Type);
	writer.WriteBytes(&kind, 1);
	writer.WriteUint16(uint16(value.m_Elements.Count()));
	for (int32 i = 0; i < value.m_Elements.Count(); i++)
	{
		WriteValueElement(writer, value.m_Elements[i]);
	}
}

bool CSceneSerializer::Serialize(
	const SceneData_t& data,
	CUtlVector<uint8>& outBytes)
{
	if (!IsValidScene(data))
	{
		return false;
	}

	uint32 fileSize = 0;
	if (!BuildFileSize(data, fileSize))
	{
		return false;
	}

	outBytes.SetCount(int32(fileSize));
	ByteWriter_t writer = { outBytes.Base(), 0 };
	writer.WriteZeros(int32(fileSize));
	writer.Seek(0);

	writer.WriteUint32(s_FileMagic);
	writer.WriteUint32(s_SceneVersion);
	writer.WriteUint32(uint32(data.m_Entities.Count()));
	WriteGUID(writer, data.m_SkyboxGUID);

	for (int32 i = 0; i < data.m_Entities.Count(); i++)
	{
		const SceneEntityData_t& entity = data.m_Entities[i];
		WriteString16(writer, entity.m_Name);
		writer.WriteUint32(uint32(entity.m_ParentIndex));
		writer.WriteUint16(uint16(entity.m_Components.Count()));

		for (int32 c = 0; c < entity.m_Components.Count(); c++)
		{
			const SceneComponentData_t& component =
				entity.m_Components[c];
			WriteString16(writer, component.m_TypeName);
			writer.WriteUint16(
				uint16(component.m_Properties.Count()));
			for (int32 p = 0; p < component.m_Properties.Count(); p++)
			{
				const ScenePropertyData_t& property =
					component.m_Properties[p];
				WriteString16(writer, property.m_Name);
				WritePropertyValue(writer, property.m_Value);
			}
		}
	}

	const uint8 hasFog = data.m_HasFog ? 1 : 0;
	writer.WriteBytes(&hasFog, 1);
	if (data.m_HasFog)
	{
		const SceneFog_t& fog = data.m_Fog;
		writer.WriteFloat32(fog.m_R);
		writer.WriteFloat32(fog.m_G);
		writer.WriteFloat32(fog.m_B);
		writer.WriteFloat32(fog.m_Density);
		writer.WriteFloat32(fog.m_HeightFalloff);
		writer.WriteFloat32(fog.m_Height);
		writer.WriteFloat32(fog.m_StartDistance);
		writer.WriteFloat32(fog.m_MaxOpacity);
	}

	const uint8 hasWind = data.m_HasWind ? 1 : 0;
	writer.WriteBytes(&hasWind, 1);
	if (data.m_HasWind)
	{
		const SceneWind_t& wind = data.m_Wind;
		writer.WriteFloat32(wind.m_DirectionX);
		writer.WriteFloat32(wind.m_DirectionZ);
		writer.WriteFloat32(wind.m_Strength);
		writer.WriteFloat32(wind.m_Speed);
	}

	return true;
}

bool CSceneSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	SceneData_t& outScene)
{
	return ParseScene(bytes, outScene);
}
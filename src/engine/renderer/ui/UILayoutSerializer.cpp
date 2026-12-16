//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/UILayoutSerializer.h"
#include "utils/ByteStream.h"
#include "dbg.h"
#include <float.h>
#include <string.h>

static const uint32 s_FileMagic =
	uint32('U') |
	(uint32('I') << 8) |
	(uint32('L') << 16) |
	(uint32('T') << 24);
static const uint32 s_MaxUIWidgets = 512;
static const uint32 s_MaxUIStrings = 4096;
static const uint32 s_MaxUIProperties = 64;
static const int32 s_HeaderSize = 20;
static const int32 s_MinimumWidgetSize = 12;
static const int32 s_MinimumPropertySize = 5;

static int32 RemainingBytes(const ByteReader_t& reader)
{
	return reader.m_Size - reader.m_Offset;
}

static bool IsFinite(float32 value)
{
	return value == value && value <= FLT_MAX && value >= -FLT_MAX;
}

static bool IsValidString(const CFixedString& value, bool allowEmpty)
{
	const uint64 length = value.Length();
	if ((!allowEmpty && length == 0) || length > 65535)
	{
		return false;
	}

	return strlen(value.c_str()) == size_t(length);
}

static bool IsValidValue(const UIValue_t& value)
{
	switch (value.m_Kind)
	{
		case UIValueKind_t::Bool:
			return true;
		case UIValueKind_t::Int32:
			return true;
		case UIValueKind_t::Float:
			return IsFinite(value.m_Floats[0]);
		case UIValueKind_t::String:
			return IsValidString(value.m_String, true);
		case UIValueKind_t::Color:
		case UIValueKind_t::Vec4:
			return IsFinite(value.m_Floats[0]) &&
				IsFinite(value.m_Floats[1]) &&
				IsFinite(value.m_Floats[2]) &&
				IsFinite(value.m_Floats[3]);
		case UIValueKind_t::Vec2:
			return IsFinite(value.m_Floats[0]) &&
				IsFinite(value.m_Floats[1]);
		case UIValueKind_t::Vec3:
			return IsFinite(value.m_Floats[0]) &&
				IsFinite(value.m_Floats[1]) &&
				IsFinite(value.m_Floats[2]);
		case UIValueKind_t::Guid:
			return true;
		case UIValueKind_t::Count:
			break;
	}

	return false;
}

static int32 ValuePayloadSize(UIValueKind_t::Enum kind)
{
	switch (kind)
	{
		case UIValueKind_t::Bool:
			return 1;
		case UIValueKind_t::Int32:
		case UIValueKind_t::Float:
		case UIValueKind_t::String:
			return 4;
		case UIValueKind_t::Color:
		case UIValueKind_t::Vec4:
		case UIValueKind_t::Guid:
			return 16;
		case UIValueKind_t::Vec2:
			return 8;
		case UIValueKind_t::Vec3:
			return 12;
		case UIValueKind_t::Count:
			break;
	}

	return 0;
}

static bool IsValidLayout(const UILayoutData_t& data)
{
	const int32 widgetCount = data.m_Widgets.Count();
	if (widgetCount < 1 || widgetCount > int32(s_MaxUIWidgets))
	{
		return false;
	}

	int32 rootCount = 0;
	int32 previousDepth = 0;
	for (int32 i = 0; i < widgetCount; i++)
	{
		const UIWidgetData_t& widget = data.m_Widgets[i];
		if (!IsValidString(widget.m_TypeName, false) ||
			(widget.m_HasName &&
				!IsValidString(widget.m_Name, true)) ||
			widget.m_Depth < 0 ||
			widget.m_Properties.Count() >
				int32(s_MaxUIProperties) ||
			(i == 0 && widget.m_Depth != 0) ||
			(i > 0 && widget.m_Depth > previousDepth + 1))
		{
			return false;
		}

		if (widget.m_Depth == 0)
		{
			rootCount++;
		}

		previousDepth = widget.m_Depth;
		for (int32 p = 0; p < widget.m_Properties.Count(); p++)
		{
			const UIPropertyData_t& property = widget.m_Properties[p];
			if (!IsValidString(property.m_Name, false) ||
				!IsValidValue(property.m_Value))
			{
				return false;
			}
		}
	}

	return rootCount == 1;
}

static int32 FindStringId(
	const CUtlVector<CFixedString>& strings,
	const CFixedString& value)
{
	for (int32 i = 0; i < strings.Count(); i++)
	{
		if (strings[i] == value)
		{
			return i;
		}
	}

	return -1;
}

static uint32 AddString(
	CUtlVector<CFixedString>& strings,
	const CFixedString& value)
{
	const int32 existing = FindStringId(strings, value);
	if (existing >= 0)
	{
		return uint32(existing);
	}

	const uint32 id = uint32(strings.Count());
	strings.AddToTail(value);

	return id;
}

static void WriteString16(ByteWriter_t& writer, const CFixedString& value)
{
	const uint16 length = uint16(value.Length());
	writer.WriteUint16(length);
	writer.WriteBytes(value.c_str(), int32(length));
}

static bool ReadString16(
	ByteReader_t& reader,
	CFixedString& outString)
{
	uint16 length = 0;
	if (!reader.ReadUint16(length) ||
		!reader.CanRead(int32(length)))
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

static bool ReadFloat32(ByteReader_t& reader, float32& outValue)
{
	return reader.ReadFloat32(outValue) && IsFinite(outValue);
}

static bool ReadPropertyValue(
	ByteReader_t& reader,
	const CUtlVector<CFixedString>& strings,
	UIValue_t& outValue)
{
	uint8 kindByte = 0;
	if (!reader.ReadBytes(&kindByte, 1) ||
		kindByte >= uint8(UIValueKind_t::Count))
	{
		return false;
	}

	outValue = UIValue_t();
	outValue.m_Kind = UIValueKind_t::Enum(kindByte);
	switch (outValue.m_Kind)
	{
		case UIValueKind_t::Bool:
		{
			uint8 value = 0;
			if (!reader.ReadBytes(&value, 1) || value > 1)
			{
				return false;
			}

			outValue.m_Bool = value != 0;

			return true;
		}
		case UIValueKind_t::Int32:
			return reader.ReadInt32(outValue.m_Int);
		case UIValueKind_t::Float:
			return ReadFloat32(reader, outValue.m_Floats[0]);
		case UIValueKind_t::String:
		{
			uint32 stringId = 0;
			if (!reader.ReadUint32(stringId) ||
				stringId >= uint32(strings.Count()))
			{
				return false;
			}

			outValue.m_String = strings[int32(stringId)];

			return true;
		}
		case UIValueKind_t::Color:
		case UIValueKind_t::Vec4:
			for (int32 i = 0; i < 4; i++)
			{
				if (!ReadFloat32(reader, outValue.m_Floats[i]))
				{
					return false;
				}
			}

			return true;
		case UIValueKind_t::Vec3:
			for (int32 i = 0; i < 3; i++)
			{
				if (!ReadFloat32(reader, outValue.m_Floats[i]))
				{
					return false;
				}
			}

			return true;
		case UIValueKind_t::Vec2:
			for (int32 i = 0; i < 2; i++)
			{
				if (!ReadFloat32(reader, outValue.m_Floats[i]))
				{
					return false;
				}
			}

			return true;
		case UIValueKind_t::Guid:
			return reader.ReadBytes(
				outValue.m_GUID.m_Data,
				int32(sizeof(outValue.m_GUID.m_Data)));
		case UIValueKind_t::Count:
			break;
	}

	return false;
}

bool CUILayoutSerializer::Serialize(
	const UILayoutData_t& data,
	CUtlVector<uint8>& outBytes)
{
	outBytes.RemoveAll();
	if (!IsValidLayout(data))
	{
		Error("[CUILayoutSerializer] field \"layout\": invalid layout data\n");

		return false;
	}

	CUtlVector<CFixedString> strings;
	CUtlVector<uint32> typeIds;
	CUtlVector<int32> nameIds;
	typeIds.SetCount(data.m_Widgets.Count());
	nameIds.SetCount(data.m_Widgets.Count());
	for (int32 i = 0; i < data.m_Widgets.Count(); i++)
	{
		const UIWidgetData_t& widget = data.m_Widgets[i];
		typeIds[i] = AddString(strings, widget.m_TypeName);
		nameIds[i] = widget.m_HasName
			? int32(AddString(strings, widget.m_Name))
			: -1;
		for (int32 p = 0; p < widget.m_Properties.Count(); p++)
		{
			const UIPropertyData_t& property = widget.m_Properties[p];
			AddString(strings, property.m_Name);
			if (property.m_Value.m_Kind == UIValueKind_t::String)
			{
				AddString(strings, property.m_Value.m_String);
			}
		}
	}

	if (strings.Count() > int32(s_MaxUIStrings))
	{
		Error(
			"[CUILayoutSerializer] field \"stringCount\": got %d\n",
			strings.Count());

		return false;
	}

	uint64 size = uint64(s_HeaderSize);
	for (int32 i = 0; i < strings.Count(); i++)
	{
		size += 2 + strings[i].Length();
	}

	for (int32 i = 0; i < data.m_Widgets.Count(); i++)
	{
		const UIWidgetData_t& widget = data.m_Widgets[i];
		size += s_MinimumWidgetSize;
		for (int32 p = 0; p < widget.m_Properties.Count(); p++)
		{
			size += 4 + 1 +
				uint64(ValuePayloadSize(
					widget.m_Properties[p].m_Value.m_Kind));
		}
	}

	if (size > 0x7fffffff)
	{
		Error("[CUILayoutSerializer] field \"data\": file too large\n");

		return false;
	}

	outBytes.SetCount(int32(size));
	ByteWriter_t writer = { outBytes.Base(), 0 };
	writer.WriteUint32(s_FileMagic);
	writer.WriteUint32(s_UIVersion);
	uint32 flags = 0;
	if (data.m_IsModal)
	{
		flags |= s_UIFlagModal;
	}

	if (data.m_IsUseSafeArea)
	{
		flags |= s_UIFlagUseSafeArea;
	}

	writer.WriteUint32(flags);
	writer.WriteUint32(uint32(strings.Count()));
	writer.WriteUint32(uint32(data.m_Widgets.Count()));
	for (int32 i = 0; i < strings.Count(); i++)
	{
		WriteString16(writer, strings[i]);
	}

	for (int32 i = 0; i < data.m_Widgets.Count(); i++)
	{
		const UIWidgetData_t& widget = data.m_Widgets[i];
		writer.WriteUint32(typeIds[i]);
		writer.WriteUint32(uint32(nameIds[i]));
		writer.WriteUint16(uint16(widget.m_Depth));
		writer.WriteUint16(uint16(widget.m_Properties.Count()));
		for (int32 p = 0; p < widget.m_Properties.Count(); p++)
		{
			const UIPropertyData_t& property = widget.m_Properties[p];
			const UIValue_t& value = property.m_Value;
			writer.WriteUint32(AddString(strings, property.m_Name));
			const uint8 kindByte = uint8(value.m_Kind);
			writer.WriteBytes(&kindByte, 1);
			switch (value.m_Kind)
			{
				case UIValueKind_t::Bool:
				{
					const uint8 byteValue = value.m_Bool ? 1 : 0;
					writer.WriteBytes(&byteValue, 1);
					break;
				}
				case UIValueKind_t::Int32:
					writer.WriteUint32(uint32(value.m_Int));
					break;
				case UIValueKind_t::Float:
					writer.WriteFloat32(value.m_Floats[0]);
					break;
				case UIValueKind_t::String:
					writer.WriteUint32(
						AddString(strings, value.m_String));
					break;
				case UIValueKind_t::Color:
				case UIValueKind_t::Vec4:
					for (int32 c = 0; c < 4; c++)
					{
						writer.WriteFloat32(value.m_Floats[c]);
					}

					break;
				case UIValueKind_t::Vec3:
					for (int32 c = 0; c < 3; c++)
					{
						writer.WriteFloat32(value.m_Floats[c]);
					}

					break;
				case UIValueKind_t::Vec2:
					for (int32 c = 0; c < 2; c++)
					{
						writer.WriteFloat32(value.m_Floats[c]);
					}

					break;
				case UIValueKind_t::Guid:
					writer.WriteBytes(
						value.m_GUID.m_Data,
						int32(sizeof(value.m_GUID.m_Data)));
					break;
				case UIValueKind_t::Count:
					break;
			}
		}
	}

	return true;
}

bool CUILayoutSerializer::Deserialize(
	const CUtlVector<uint8>& bytes,
	UILayoutData_t& outLayout)
{
	outLayout = UILayoutData_t();
	if (bytes.Count() < s_HeaderSize)
	{
		Error(
			"[CUILayoutSerializer] field \"header\": expected at "
			"least %d bytes, got %d\n",
			s_HeaderSize,
			bytes.Count());

		return false;
	}

	ByteReader_t reader = { bytes.Base(), bytes.Count(), 0 };
	uint32 magic = 0;
	uint32 version = 0;
	uint32 flags = 0;
	uint32 stringCount = 0;
	uint32 widgetCount = 0;
	if (!reader.ReadUint32(magic) ||
		!reader.ReadUint32(version) ||
		!reader.ReadUint32(flags) ||
		!reader.ReadUint32(stringCount) ||
		!reader.ReadUint32(widgetCount))
	{
		Error(
			"[CUILayoutSerializer] field \"header\": "
			"truncated header\n");

		return false;
	}

	if (magic != s_FileMagic)
	{
		Error(
			"[CUILayoutSerializer] field \"magic\": expected "
			"0x%08x, got 0x%08x\n",
			s_FileMagic,
			magic);

		return false;
	}

	if (version != s_UIVersion)
	{
		Error(
			"[CUILayoutSerializer] field \"version\": expected "
			"%u, got %u\n",
			s_UIVersion,
			version);

		return false;
	}

	if ((flags & ~(s_UIFlagModal | s_UIFlagUseSafeArea)) != 0)
	{
		Error(
			"[CUILayoutSerializer] field \"flags\": got 0x%08x\n",
			flags);

		return false;
	}

	if (stringCount > s_MaxUIStrings ||
		int64(stringCount) * 2 >
			int64(bytes.Count() - s_HeaderSize))
	{
		Error(
			"[CUILayoutSerializer] field \"stringCount\": got %u "
			"for %d bytes\n",
			stringCount,
			bytes.Count());

		return false;
	}

	if (widgetCount < 1 ||
		widgetCount > s_MaxUIWidgets ||
		int64(widgetCount) * s_MinimumWidgetSize >
			int64(RemainingBytes(reader)))
	{
		Error(
			"[CUILayoutSerializer] field \"widgetCount\": got %u "
			"for %d bytes\n",
			widgetCount,
			bytes.Count());

		return false;
	}

	CUtlVector<CFixedString> strings;
	strings.SetCount(int32(stringCount));
	for (int32 i = 0; i < strings.Count(); i++)
	{
		if (!ReadString16(reader, strings[i]))
		{
			Error(
				"[CUILayoutSerializer] field \"stringTable\": "
				"string %d is invalid\n",
				i);

			return false;
		}
	}

	outLayout.m_IsModal = (flags & s_UIFlagModal) != 0;
	outLayout.m_IsUseSafeArea =
		(flags & s_UIFlagUseSafeArea) != 0;
	outLayout.m_Widgets.SetCount(int32(widgetCount));
	int32 rootCount = 0;
	int32 previousDepth = 0;
	for (int32 i = 0; i < outLayout.m_Widgets.Count(); i++)
	{
		UIWidgetData_t& widget = outLayout.m_Widgets[i];
		uint32 typeId = 0;
		uint32 nameId = 0;
		uint16 depth = 0;
		uint16 propertyCount = 0;
		if (!reader.ReadUint32(typeId) ||
			!reader.ReadUint32(nameId) ||
			!reader.ReadUint16(depth) ||
			!reader.ReadUint16(propertyCount))
		{
			Error(
				"[CUILayoutSerializer] field \"widgetHeader\": "
				"widget %d has a truncated header\n",
				i);

			return false;
		}

		if (typeId >= stringCount)
		{
			Error(
				"[CUILayoutSerializer] field \"widgetType\": "
				"widget %d got string id %u\n",
				i,
				typeId);

			return false;
		}

		widget.m_TypeName = strings[int32(typeId)];
		if (widget.m_TypeName.Length() == 0)
		{
			Error(
				"[CUILayoutSerializer] field \"widgetType\": "
				"widget %d has an empty type name\n",
				i);

			return false;
		}

		if (int32(nameId) != -1)
		{
			if (nameId >= stringCount)
			{
				Error(
					"[CUILayoutSerializer] field \"widgetName\": "
					"widget %d got string id %u\n",
					i,
					nameId);

				return false;
			}

			widget.m_Name = strings[int32(nameId)];
			widget.m_HasName = true;
		}

		if ((i == 0 && depth != 0) ||
			(i > 0 && int32(depth) > previousDepth + 1))
		{
			Error(
				"[CUILayoutSerializer] field \"widgetDepth\": "
				"widget %d got depth %u\n",
				i,
				unsigned(depth));

			return false;
		}

		if (depth == 0)
		{
			rootCount++;
		}

		widget.m_Depth = int32(depth);
		previousDepth = int32(depth);
		if (propertyCount > s_MaxUIProperties ||
			(propertyCount > 0 &&
				int32(propertyCount) >
					RemainingBytes(reader) /
						s_MinimumPropertySize))
		{
			Error(
				"[CUILayoutSerializer] field \"propertyCount\": "
				"widget %d got %u\n",
				i,
				unsigned(propertyCount));

			return false;
		}

		widget.m_Properties.SetCount(int32(propertyCount));
		for (int32 p = 0;
			p < widget.m_Properties.Count();
			p++)
		{
			UIPropertyData_t& property = widget.m_Properties[p];
			uint32 propertyNameId = 0;
			if (!reader.ReadUint32(propertyNameId))
			{
				Error(
					"[CUILayoutSerializer] field \"propertyName\": "
					"widget %d property %d is truncated\n",
					i,
					p);

				return false;
			}

			if (propertyNameId >= stringCount ||
				strings[int32(propertyNameId)].Length() == 0)
			{
				Error(
					"[CUILayoutSerializer] field \"propertyName\": "
					"widget %d property %d got string id %u\n",
					i,
					p,
					propertyNameId);

				return false;
			}

			property.m_Name = strings[int32(propertyNameId)];
			if (!ReadPropertyValue(reader, strings, property.m_Value))
			{
				Error(
					"[CUILayoutSerializer] field \"propertyValue\": "
					"widget %d property %d (%s) is invalid\n",
					i,
					p,
					property.m_Name.c_str());

				return false;
			}
		}
	}

	if (rootCount != 1 ||
		reader.m_Offset != bytes.Count())
	{
		Error(
			"[CUILayoutSerializer] field \"data\": expected one "
			"root and no trailing bytes at offset %d of %d\n",
			reader.m_Offset,
			bytes.Count());

		return false;
	}

	return true;
}
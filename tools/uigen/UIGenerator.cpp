//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "UIGenerator.h"
#include "renderer/ui/UILayoutSerializer.h"
#include "tools/common/FileIO.h"
#include "tools/common/JSONUtils.h"
#include "yyjson/yyjson.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

struct UIEnumGroup_t
{
	enum Enum
	{
		None,
		LayoutMode,
		SizeMode,
		Align
	};
};

static const char* s_UILayoutModeNames[] =
{
	"None",
	"Vertical",
	"Horizontal"
};
static const char* s_UISizeModeNames[] =
{
	"Reference",
	"ExactPixels",
	"FitContent"
};
static const char* s_UIAlignNames[] =
{
	"Left",
	"Center",
	"Right"
};

static inline int32 UIEnumValueCount(UIEnumGroup_t::Enum group)
{
	switch (group)
	{
		case UIEnumGroup_t::LayoutMode:
			return int32(sizeof(s_UILayoutModeNames) /
				sizeof(s_UILayoutModeNames[0]));
		case UIEnumGroup_t::SizeMode:
			return int32(sizeof(s_UISizeModeNames) /
				sizeof(s_UISizeModeNames[0]));
		case UIEnumGroup_t::Align:
			return int32(sizeof(s_UIAlignNames) /
				sizeof(s_UIAlignNames[0]));
		case UIEnumGroup_t::None:
			break;
	}

	return 0;
}

static inline int32 UIEnumValueFromName(
	UIEnumGroup_t::Enum group,
	const char* pName)
{
	if (!pName)
	{
		return -1;
	}

	const char** pNames = nullptr;
	if (group == UIEnumGroup_t::LayoutMode)
	{
		pNames = s_UILayoutModeNames;
	}
	else if (group == UIEnumGroup_t::SizeMode)
	{
		pNames = s_UISizeModeNames;
	}
	else if (group == UIEnumGroup_t::Align)
	{
		pNames = s_UIAlignNames;
	}

	const int32 count = UIEnumValueCount(group);
	for (int32 i = 0; i < count; i++)
	{
		if (strcmp(pNames[i], pName) == 0)
		{
			return i;
		}
	}

	return -1;
}

static inline bool UIEnumValueIsValid(
	UIEnumGroup_t::Enum group,
	int32 value)
{
	return value >= 0 && value < UIEnumValueCount(group);
}

static inline const char* UIValueKindName(UIValueKind_t::Enum kind)
{
	switch (kind)
	{
		case UIValueKind_t::Bool:
			return "bool";
		case UIValueKind_t::Int32:
			return "int32";
		case UIValueKind_t::Float:
			return "float";
		case UIValueKind_t::String:
			return "string";
		case UIValueKind_t::Color:
			return "color";
		case UIValueKind_t::Vec2:
			return "vec2";
		case UIValueKind_t::Vec3:
			return "vec3";
		case UIValueKind_t::Vec4:
			return "vec4";
		case UIValueKind_t::Guid:
			return "guid";
		case UIValueKind_t::Count:
			break;
	}

	return "unknown";
}

struct UIPropertySpec_t
{
	const char* m_Name;
	UIValueKind_t::Enum m_Kind;
	UIEnumGroup_t::Enum m_EnumGroup;
	bool m_IsAssetRef;

	UIPropertySpec_t() :
		m_Name(nullptr),
		m_Kind(UIValueKind_t::String),
		m_EnumGroup(UIEnumGroup_t::None),
		m_IsAssetRef(false)
	{
	}

	UIPropertySpec_t(
		const char* pName,
		UIValueKind_t::Enum kind) :
		m_Name(pName),
		m_Kind(kind),
		m_EnumGroup(UIEnumGroup_t::None),
		m_IsAssetRef(false)
	{
	}

	UIPropertySpec_t(
		const char* pName,
		UIValueKind_t::Enum kind,
		UIEnumGroup_t::Enum group) :
		m_Name(pName),
		m_Kind(kind),
		m_EnumGroup(group),
		m_IsAssetRef(false)
	{
	}

	UIPropertySpec_t(
		const char* pName,
		UIValueKind_t::Enum kind,
		bool isAssetRef) :
		m_Name(pName),
		m_Kind(kind),
		m_EnumGroup(UIEnumGroup_t::None),
		m_IsAssetRef(isAssetRef)
	{
	}
};

static const UIPropertySpec_t s_UICommonPropertySpecs[] =
{
	UIPropertySpec_t("visible", UIValueKind_t::Bool),
	UIPropertySpec_t("enabled", UIValueKind_t::Bool),
	UIPropertySpec_t("focusable", UIValueKind_t::Bool),
	UIPropertySpec_t("ignorePointer", UIValueKind_t::Bool),
	UIPropertySpec_t("clipChildren", UIValueKind_t::Bool),
	UIPropertySpec_t("useSafeArea", UIValueKind_t::Bool),
	UIPropertySpec_t("anchorMin", UIValueKind_t::Vec2),
	UIPropertySpec_t("anchorMax", UIValueKind_t::Vec2),
	UIPropertySpec_t("pivot", UIValueKind_t::Vec2),
	UIPropertySpec_t("size", UIValueKind_t::Vec2),
	UIPropertySpec_t("offsetMin", UIValueKind_t::Vec2),
	UIPropertySpec_t("offsetMax", UIValueKind_t::Vec2),
	UIPropertySpec_t("padding", UIValueKind_t::Vec4),
	UIPropertySpec_t("spacing", UIValueKind_t::Float),
	UIPropertySpec_t(
		"sizeMode",
		UIValueKind_t::Int32,
		UIEnumGroup_t::SizeMode),
	UIPropertySpec_t(
		"layoutMode",
		UIValueKind_t::Int32,
		UIEnumGroup_t::LayoutMode),
	UIPropertySpec_t(
		"layoutAlign",
		UIValueKind_t::Int32,
		UIEnumGroup_t::Align),
	UIPropertySpec_t("worldAnchorEntity", UIValueKind_t::String),
	UIPropertySpec_t("worldAnchorOffset", UIValueKind_t::Vec3),
	UIPropertySpec_t("worldHeight", UIValueKind_t::Float)
};
static const int32 s_UICommonPropertySpecCount =
	int32(sizeof(s_UICommonPropertySpecs) /
		sizeof(s_UICommonPropertySpecs[0]));

static const UIPropertySpec_t s_UIFramePropertySpecs[] =
{
	UIPropertySpec_t("color", UIValueKind_t::Color),
	UIPropertySpec_t(
		"material",
		UIValueKind_t::String,
		true),
	UIPropertySpec_t("outlineColor", UIValueKind_t::Color),
	UIPropertySpec_t("outlineWidth", UIValueKind_t::Float)
};
static const int32 s_UIFramePropertySpecCount =
	int32(sizeof(s_UIFramePropertySpecs) /
		sizeof(s_UIFramePropertySpecs[0]));

static const UIPropertySpec_t s_UITextPropertySpecs[] =
{
	UIPropertySpec_t("text", UIValueKind_t::String),
	UIPropertySpec_t("fontName", UIValueKind_t::String),
	UIPropertySpec_t("fontSize", UIValueKind_t::Float),
	UIPropertySpec_t("color", UIValueKind_t::Color),
	UIPropertySpec_t(
		"align",
		UIValueKind_t::Int32,
		UIEnumGroup_t::Align),
	UIPropertySpec_t("outlineColor", UIValueKind_t::Color),
	UIPropertySpec_t("outlineWidth", UIValueKind_t::Float),
	UIPropertySpec_t("maxWidth", UIValueKind_t::Float)
};
static const int32 s_UITextPropertySpecCount =
	int32(sizeof(s_UITextPropertySpecs) /
		sizeof(s_UITextPropertySpecs[0]));

static const UIPropertySpec_t s_UIButtonPropertySpecs[] =
{
	UIPropertySpec_t("fillColor", UIValueKind_t::Color),
	UIPropertySpec_t("focusedFillColor", UIValueKind_t::Color),
	UIPropertySpec_t("hoveredFillColor", UIValueKind_t::Color),
	UIPropertySpec_t("pressedFillColor", UIValueKind_t::Color),
	UIPropertySpec_t("focusedOutlineWidth", UIValueKind_t::Float)
};
static const int32 s_UIButtonPropertySpecCount =
	int32(sizeof(s_UIButtonPropertySpecs) /
		sizeof(s_UIButtonPropertySpecs[0]));

static const UIPropertySpec_t s_UIImagePropertySpecs[] =
{
	UIPropertySpec_t(
		"material",
		UIValueKind_t::String,
		true),
	UIPropertySpec_t("tintColor", UIValueKind_t::Color)
};
static const int32 s_UIImagePropertySpecCount =
	int32(sizeof(s_UIImagePropertySpecs) /
		sizeof(s_UIImagePropertySpecs[0]));

struct UIWidgetTypeSpec_t
{
	const char* m_TypeName;
	const UIPropertySpec_t* m_pProperties;
	const UIPropertySpec_t* m_pBaseProperties;
	int32 m_PropertyCount;
	int32 m_BasePropertyCount;

	UIWidgetTypeSpec_t() :
		m_TypeName(nullptr),
		m_pProperties(nullptr),
		m_pBaseProperties(nullptr),
		m_PropertyCount(0),
		m_BasePropertyCount(0)
	{
	}

	UIWidgetTypeSpec_t(
		const char* pTypeName,
		const UIPropertySpec_t* pProperties,
		int32 propertyCount) :
		m_TypeName(pTypeName),
		m_pProperties(pProperties),
		m_pBaseProperties(nullptr),
		m_PropertyCount(propertyCount),
		m_BasePropertyCount(0)
	{
	}

	UIWidgetTypeSpec_t(
		const char* pTypeName,
		const UIPropertySpec_t* pProperties,
		int32 propertyCount,
		const UIPropertySpec_t* pBaseProperties,
		int32 basePropertyCount) :
		m_TypeName(pTypeName),
		m_pProperties(pProperties),
		m_pBaseProperties(pBaseProperties),
		m_PropertyCount(propertyCount),
		m_BasePropertyCount(basePropertyCount)
	{
	}
};

static const UIWidgetTypeSpec_t s_UILayoutWidgetTypeSpecs[] =
{
	UIWidgetTypeSpec_t("CWidget", nullptr, 0),
	UIWidgetTypeSpec_t(
		"CFrameWidget",
		s_UIFramePropertySpecs,
		s_UIFramePropertySpecCount),
	UIWidgetTypeSpec_t(
		"CTextWidget",
		s_UITextPropertySpecs,
		s_UITextPropertySpecCount),
	UIWidgetTypeSpec_t(
		"CButtonWidget",
		s_UIButtonPropertySpecs,
		s_UIButtonPropertySpecCount,
		s_UITextPropertySpecs,
		s_UITextPropertySpecCount),
	UIWidgetTypeSpec_t(
		"CImageWidget",
		s_UIImagePropertySpecs,
		s_UIImagePropertySpecCount)
};
static const int32 s_UILayoutWidgetTypeSpecCount =
	int32(sizeof(s_UILayoutWidgetTypeSpecs) /
		sizeof(s_UILayoutWidgetTypeSpecs[0]));

static inline const UIWidgetTypeSpec_t* FindUIWidgetTypeSpec(
	const char* pTypeName)
{
	if (!pTypeName)
	{
		return nullptr;
	}

	for (int32 i = 0; i < s_UILayoutWidgetTypeSpecCount; i++)
	{
		if (strcmp(s_UILayoutWidgetTypeSpecs[i].m_TypeName, pTypeName) == 0)
		{
			return &s_UILayoutWidgetTypeSpecs[i];
		}
	}

	return nullptr;
}

static inline const UIPropertySpec_t* FindUIPropertySpec(
	const UIWidgetTypeSpec_t& type,
	const char* pName)
{
	if (!pName)
	{
		return nullptr;
	}

	for (int32 i = 0; i < s_UICommonPropertySpecCount; i++)
	{
		if (strcmp(s_UICommonPropertySpecs[i].m_Name, pName) == 0)
		{
			return &s_UICommonPropertySpecs[i];
		}
	}

	for (int32 i = 0; i < type.m_BasePropertyCount; i++)
	{
		if (strcmp(type.m_pBaseProperties[i].m_Name, pName) == 0)
		{
			return &type.m_pBaseProperties[i];
		}
	}

	for (int32 i = 0; i < type.m_PropertyCount; i++)
	{
		if (strcmp(type.m_pProperties[i].m_Name, pName) == 0)
		{
			return &type.m_pProperties[i];
		}
	}

	return nullptr;
}

static const size_t s_MaxStringLength = 65535;
static const size_t s_GUIDHexLength = 32;

struct AssetDbEntry_t
{
	AssetGUID_t m_GUID;
	std::string m_Path;
};

struct UIParseContext_t
{
	std::vector<AssetDbEntry_t> m_AssetsDb;
	std::vector<std::string> m_Names;
	UILayoutData_t m_Layout;
};

static uint32 ReadLe32(const uint8* pData)
{
	return uint32(pData[0]) |
		(uint32(pData[1]) << 8) |
		(uint32(pData[2]) << 16) |
		(uint32(pData[3]) << 24);
}

static uint32 ReadLe16(const uint8* pData)
{
	return uint32(pData[0]) | (uint32(pData[1]) << 8);
}

static bool LoadAssetsDb(
	const char* pPath,
	std::vector<AssetDbEntry_t>& outEntries,
	CFixedString& outError)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return FailValue(outError, "failed to read assets database", pPath);
	}

	if (bytes.Count() < 12 ||
		memcmp(bytes.Base(), "ASDB", 4) != 0)
	{
		return FailValue(outError, "invalid assets database", pPath);
	}

	if (ReadLe32(bytes.Base() + 4) != 1)
	{
		return FailValue(
			outError,
			"unsupported assets database version in",
			pPath);
	}

	const uint32 count = ReadLe32(bytes.Base() + 8);
	if (count > uint32(bytes.Count()) / 20)
	{
		return FailValue(outError, "invalid assets database count in", pPath);
	}

	int32 offset = 12;
	for (uint32 i = 0; i < count; i++)
	{
		if (offset + 19 > bytes.Count())
		{
			return FailValue(
				outError,
				"truncated assets database entry in",
				pPath);
		}

		AssetDbEntry_t entry;
		memcpy(
			entry.m_GUID.m_Data,
			bytes.Base() + offset,
			sizeof(entry.m_GUID.m_Data));
		offset += 16;
		offset += 1;
		const uint32 pathLength = ReadLe16(bytes.Base() + offset);
		offset += 2;
		if (pathLength < 1 ||
			pathLength > 1023 ||
			offset + int32(pathLength) > bytes.Count())
		{
			return FailValue(
				outError,
				"invalid assets database path in",
				pPath);
		}

		entry.m_Path.assign(
			reinterpret_cast<const char*>(bytes.Base() + offset),
			pathLength);
		if (entry.m_Path.find('\0') != std::string::npos)
		{
			return FailValue(
				outError,
				"invalid assets database path in",
				pPath);
		}

		offset += int32(pathLength);
		outEntries.push_back(entry);
	}

	return true;
}

static bool FailProperty(
	CFixedString& outError,
	const char* pMessage,
	const std::string& widgetName,
	const std::string& propertyName)
{
	char buffer[s_ErrorBufferSize];
	snprintf(
		buffer,
		sizeof(buffer),
		"%s (widget '%s', property '%s')",
		pMessage,
		widgetName.c_str(),
		propertyName.c_str());
	outError = buffer;

	return false;
}

static bool ConvertNumberArray(
	yyjson_val* pValue,
	size_t expectedCount,
	float32* pOutValues,
	const std::string& widgetName,
	const std::string& propertyName,
	CFixedString& outError)
{
	if (!yyjson_is_arr(pValue) ||
		yyjson_arr_size(pValue) != expectedCount)
	{
		char buffer[s_ErrorBufferSize];
		snprintf(
			buffer,
			sizeof(buffer),
			"expected an array of %u numbers (widget '%s', "
			"property '%s')",
			unsigned(expectedCount),
			widgetName.c_str(),
			propertyName.c_str());
		outError = buffer;

		return false;
	}

	for (size_t i = 0; i < expectedCount; i++)
	{
		if (!ConvertNumber(yyjson_arr_get(pValue, i), pOutValues[i]))
		{
			return FailProperty(
				outError,
				"expected a number",
				widgetName,
				propertyName);
		}
	}

	return true;
}

static bool ConvertAssetRef(
	yyjson_val* pValue,
	const UIParseContext_t& context,
	const std::string& widgetName,
	const std::string& propertyName,
	UIValue_t& outValue,
	CFixedString& outError)
{
	std::string text;
	if (!ConvertString(
			pValue,
			propertyName.c_str(),
			s_MaxStringLength,
			false,
			text,
			outError))
	{
		return false;
	}

	for (size_t i = 0; i < context.m_AssetsDb.size(); i++)
	{
		if (context.m_AssetsDb[i].m_Path == text)
		{
			outValue.m_Kind = UIValueKind_t::Guid;
			outValue.m_GUID = context.m_AssetsDb[i].m_GUID;

			return true;
		}
	}

	if (text.size() == s_GUIDHexLength)
	{
		AssetGUID_t guid;
		if (guid.ReadHex(text.c_str()) && guid.IsValid())
		{
			outValue.m_Kind = UIValueKind_t::Guid;
			outValue.m_GUID = guid;

			return true;
		}
	}

	outValue.m_Kind = UIValueKind_t::String;
	outValue.m_String = CFixedString(text);

	return true;
}

static bool ConvertProperty(
	const UIPropertySpec_t& spec,
	yyjson_val* pValue,
	const UIParseContext_t& context,
	const std::string& widgetName,
	UIPropertyData_t& outProperty,
	CFixedString& outError)
{
	outProperty.m_Name = CFixedString(spec.m_Name);
	UIValue_t& value = outProperty.m_Value;
	value = UIValue_t();
	const std::string propertyName(spec.m_Name);
	switch (spec.m_Kind)
	{
		case UIValueKind_t::Bool:
			if (!yyjson_is_bool(pValue))
			{
				return FailProperty(
					outError,
					"expected a bool",
					widgetName,
					propertyName);
			}

			value.m_Kind = UIValueKind_t::Bool;
			value.m_Bool = yyjson_get_bool(pValue);

			return true;
		case UIValueKind_t::Int32:
		{
			value.m_Kind = UIValueKind_t::Int32;
			if (spec.m_EnumGroup != UIEnumGroup_t::None &&
				yyjson_is_str(pValue))
			{
				const std::string text(
					yyjson_get_str(pValue),
					yyjson_get_len(pValue));
				const int32 enumValue = UIEnumValueFromName(
					spec.m_EnumGroup,
					text.c_str());
				if (enumValue < 0)
				{
					return FailValue(
						outError,
						"unknown enum value for property",
						text);
				}

				value.m_Int = enumValue;

				return true;
			}

			if (!yyjson_is_int(pValue) && !yyjson_is_uint(pValue))
			{
				return FailProperty(
					outError,
					"expected an integer",
					widgetName,
					propertyName);
			}

			int64 intValue = 0;
			if (yyjson_is_uint(pValue))
			{
				const uint64 unsignedValue = yyjson_get_uint(pValue);
				if (unsignedValue > uint64(INT_MAX))
				{
					return FailProperty(
						outError,
						"integer out of range",
						widgetName,
						propertyName);
				}

				intValue = int64(unsignedValue);
			}
			else
			{
				intValue = yyjson_get_sint(pValue);
				if (intValue < int64(INT_MIN) ||
					intValue > int64(INT_MAX))
				{
					return FailProperty(
						outError,
						"integer out of range",
						widgetName,
						propertyName);
				}
			}

			value.m_Int = int32(intValue);
			if (spec.m_EnumGroup != UIEnumGroup_t::None &&
				!UIEnumValueIsValid(spec.m_EnumGroup, value.m_Int))
			{
				return FailProperty(
					outError,
					"enum value out of range",
					widgetName,
					propertyName);
			}

			return true;
		}
		case UIValueKind_t::Float:
			if (!ConvertNumber(pValue, value.m_Floats[0]))
			{
				return FailProperty(
					outError,
					"expected a number",
					widgetName,
					propertyName);
			}

			value.m_Kind = UIValueKind_t::Float;

			return true;
		case UIValueKind_t::String:
			if (spec.m_IsAssetRef)
			{
				return ConvertAssetRef(
					pValue,
					context,
					widgetName,
					propertyName,
					value,
					outError);
			}
		{
			std::string text;
			if (!ConvertString(
					pValue,
					propertyName.c_str(),
					s_MaxStringLength,
					true,
					text,
					outError))
			{
				return FailProperty(
					outError,
					"expected a string",
					widgetName,
					propertyName);
			}

			value.m_Kind = UIValueKind_t::String;
			value.m_String = CFixedString(text);

			return true;
		}
		case UIValueKind_t::Color:
			value.m_Kind = UIValueKind_t::Color;

			return ConvertNumberArray(
				pValue,
				4,
				value.m_Floats,
				widgetName,
				propertyName,
				outError);
		case UIValueKind_t::Vec2:
			value.m_Kind = UIValueKind_t::Vec2;

			return ConvertNumberArray(
				pValue,
				2,
				value.m_Floats,
				widgetName,
				propertyName,
				outError);
		case UIValueKind_t::Vec4:
			value.m_Kind = UIValueKind_t::Vec4;

			return ConvertNumberArray(
				pValue,
				4,
				value.m_Floats,
				widgetName,
				propertyName,
				outError);
		case UIValueKind_t::Vec3:
			value.m_Kind = UIValueKind_t::Vec3;

			return ConvertNumberArray(
				pValue,
				3,
				value.m_Floats,
				widgetName,
				propertyName,
				outError);
		case UIValueKind_t::Guid:
		case UIValueKind_t::Count:
			break;
	}

	return FailProperty(
		outError,
		"unsupported property kind",
		widgetName,
		propertyName);
}

static bool ParseWidget(
	yyjson_val* pWidget,
	int32 depth,
	UIParseContext_t& context,
	CFixedString& outError);

static bool ParseChildren(
	yyjson_val* pChildren,
	int32 depth,
	UIParseContext_t& context,
	CFixedString& outError)
{
	if (!yyjson_is_arr(pChildren))
	{
		return Fail(outError, "widget children must be an array");
	}

	const size_t count = yyjson_arr_size(pChildren);
	for (size_t i = 0; i < count; i++)
	{
		yyjson_val* pChild = yyjson_arr_get(pChildren, i);
		if (!yyjson_is_obj(pChild))
		{
			char buffer[s_ErrorBufferSize];
			snprintf(
				buffer,
				sizeof(buffer),
				"field \"children\": child %u must be an object",
				unsigned(i));
			outError = buffer;

			return false;
		}

		if (!ParseWidget(pChild, depth, context, outError))
		{
			return false;
		}
	}

	return true;
}

static bool ParseWidget(
	yyjson_val* pWidget,
	int32 depth,
	UIParseContext_t& context,
	CFixedString& outError)
{

	if (HasDuplicateKeys(pWidget))
	{
		return Fail(outError, "duplicate key in widget");
	}

	yyjson_val* pType = nullptr;
	yyjson_val* pName = nullptr;
	yyjson_val* pChildren = nullptr;
	yyjson_obj_iter iter = yyjson_obj_iter_with(pWidget);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
		if (key == "type")
		{
			pType = pValue;
		}
		else if (key == "name")
		{
			pName = pValue;
		}
		else if (key == "children")
		{
			pChildren = pValue;
		}
	}

	if (!pType)
	{
		return Fail(outError, "widget is missing field \"type\"");
	}

	std::string typeName;
	if (!ConvertString(
			pType,
			"widget type",
			s_MaxStringLength,
			false,
			typeName,
			outError))
	{
		return false;
	}

	const UIWidgetTypeSpec_t* pSpec =
		FindUIWidgetTypeSpec(typeName.c_str());
	if (!pSpec)
	{
		return FailValue(outError, "unknown widget type", typeName);
	}

	std::string widgetName;
	bool hasName = false;
	if (pName)
	{
		if (!ConvertString(
				pName,
				"widget name",
				s_MaxStringLength,
				false,
				widgetName,
				outError))
		{
			return false;
		}

		for (size_t i = 0; i < context.m_Names.size(); i++)
		{
			if (context.m_Names[i] == widgetName)
			{
				return FailValue(
					outError,
					"duplicate widget name",
					widgetName);
			}
		}

		context.m_Names.push_back(widgetName);
		hasName = true;
	}

	const std::string widgetLabel = hasName ? widgetName : typeName;
	UIWidgetData_t widget;
	widget.m_TypeName = CFixedString(typeName);
	widget.m_Name = CFixedString(widgetName);
	widget.m_HasName = hasName;
	widget.m_Depth = depth;
	yyjson_obj_iter propertyIter = yyjson_obj_iter_with(pWidget);
	yyjson_val* pPropertyKey;
	while ((pPropertyKey = yyjson_obj_iter_next(&propertyIter)))
	{
		const std::string key(
			yyjson_get_str(pPropertyKey),
			yyjson_get_len(pPropertyKey));
		if (key == "type" || key == "name" || key == "children")
		{
			continue;
		}

		const UIPropertySpec_t* pPropertySpec =
			FindUIPropertySpec(*pSpec, key.c_str());
		if (!pPropertySpec)
		{
			char buffer[s_ErrorBufferSize];
			snprintf(
				buffer,
				sizeof(buffer),
				"unknown property '%s' for widget type '%s'",
				key.c_str(),
				typeName.c_str());
			outError = buffer;

			return false;
		}


		UIPropertyData_t property;
		if (!ConvertProperty(
				*pPropertySpec,
				yyjson_obj_iter_get_val(pPropertyKey),
				context,
				widgetLabel,
				property,
				outError))
		{
			return false;
		}

		widget.m_Properties.AddToTail(property);
	}

	context.m_Layout.m_Widgets.AddToTail(widget);
	if (pChildren &&
		!ParseChildren(pChildren, depth + 1, context, outError))
	{
		return false;
	}

	return true;
}

static bool ParseLayoutObject(
	yyjson_val* pLayout,
	UILayoutData_t& outLayout,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pLayout))
	{
		return Fail(outError, "field \"layout\" must be an object");
	}

	if (HasDuplicateKeys(pLayout))
	{
		return Fail(outError, "duplicate key in layout");
	}

	yyjson_obj_iter iter = yyjson_obj_iter_with(pLayout);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
		if (key == "modal")
		{
			if (!yyjson_is_bool(pValue))
			{
				return Fail(outError, "layout modal must be a bool");
			}

			outLayout.m_IsModal = yyjson_get_bool(pValue);
		}
		else if (key == "useSafeArea")
		{
			if (!yyjson_is_bool(pValue))
			{
				return Fail(
					outError,
					"layout useSafeArea must be a bool");
			}

			outLayout.m_IsUseSafeArea = yyjson_get_bool(pValue);
		}
		else
		{
			return FailValue(outError, "unknown layout key", key);
		}
	}

	return true;
}

static bool ParseRoot(
	yyjson_val* pRoot,
	UIParseContext_t& context,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pRoot))
	{
		return Fail(outError, "field \"root\" must be an object");
	}

	return ParseWidget(pRoot, 0, context, outError);
}

bool CUIGenerator::Generate(
	const char* pInputPath,
	const char* pOutputPath,
	const char* pAssetsDbPath,
	CFixedString& outError)
{
	outError = "";
	CUtlVector<uint8> bytes;
	yyjson_doc* pDocument = nullptr;
	if (!ReadJsonFile(pInputPath, bytes, pDocument, outError))
	{
		return false;
	}

	UIParseContext_t context;
	if (pAssetsDbPath && pAssetsDbPath[0] &&
		!LoadAssetsDb(pAssetsDbPath, context.m_AssetsDb, outError))
	{
		yyjson_doc_free(pDocument);

		return false;
	}

	bool isParsed = false;
	yyjson_val* pRoot = yyjson_doc_get_root(pDocument);
	if (!yyjson_is_obj(pRoot))
	{
		Fail(outError, "layout root must be an object");
	}
	else if (HasDuplicateKeys(pRoot))
	{
		Fail(outError, "duplicate key in layout root");
	}
	else
	{
		yyjson_val* pRootWidget = nullptr;
		isParsed = true;
		yyjson_obj_iter iter = yyjson_obj_iter_with(pRoot);
		yyjson_val* pKey;
		while (isParsed &&
			(pKey = yyjson_obj_iter_next(&iter)))
		{
			const std::string key(
				yyjson_get_str(pKey),
				yyjson_get_len(pKey));
			yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
			if (key == "layout")
			{
				isParsed = ParseLayoutObject(
					pValue,
					context.m_Layout,
					outError);
			}
			else if (key == "root")
			{
				pRootWidget = pValue;
			}
			else
			{
				FailValue(outError, "unknown layout key", key);
				isParsed = false;
			}
		}

		if (isParsed && !pRootWidget)
		{
			Fail(outError, "layout is missing field \"root\"");
			isParsed = false;
		}

		if (isParsed)
		{
			isParsed = ParseRoot(pRootWidget, context, outError);
		}
	}

	yyjson_doc_free(pDocument);
	if (!isParsed)
	{
		return false;
	}

	CUtlVector<uint8> outBytes;
	if (!CUILayoutSerializer::Serialize(context.m_Layout, outBytes))
	{
		return Fail(outError, "failed to serialize layout");
	}

	if (!WriteFile(pOutputPath, outBytes))
	{
		remove(pOutputPath);

		return Fail(outError, "failed to write file");
	}

	printf(
		"%s: %d widgets, %d bytes\n",
		pOutputPath,
		int(context.m_Layout.m_Widgets.Count()),
		int(outBytes.Count()));

	return true;
}

static void PrintUsage()
{
	fprintf(
		stderr,
		"usage: uigen <input.ui.json> <output.ui> "
		"[--assets-db <path>]\n");
}

static int GenerateFile(
	const char* pInputPath,
	const char* pOutputPath,
	const char* pAssetsDbPath)
{
	CFixedString error;
	if (!CUIGenerator::Generate(
			pInputPath,
			pOutputPath,
			pAssetsDbPath,
			error))
	{
		fprintf(
			stderr,
			"error: %s: %s\n",
			pInputPath,
			error.c_str());

		return 1;
	}

	return 0;
}

int main(int argc, char* argv[])
{
	if (argc >= 2 && strcmp(argv[1], "--version") == 0)
	{
		if (argc == 2)
		{
			printf("uigen 1\nui %u\n", unsigned(s_UIVersion));

			return 0;
		}

		fprintf(stderr, "error: uigen: --version takes no arguments\n");
		PrintUsage();

		return 2;
	}

	const char* pAssetsDbPath = nullptr;
	if (argc == 3)
	{
		return GenerateFile(argv[1], argv[2], nullptr);
	}

	if (argc == 5 && strcmp(argv[3], "--assets-db") == 0)
	{
		pAssetsDbPath = argv[4];
	}
	else if (argc == 4 &&
		strncmp(argv[3], "--assets-db=", 12) == 0)
	{
		pAssetsDbPath = argv[3] + 12;
	}

	if (pAssetsDbPath)
	{
		return GenerateFile(argv[1], argv[2], pAssetsDbPath);
	}

	PrintUsage();

	return 2;
}
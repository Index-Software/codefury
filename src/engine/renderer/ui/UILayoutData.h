//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef UI_LAYOUT_DATA_H
#define UI_LAYOUT_DATA_H

#pragma once

#include "platform.h"
#include "utils/AssetDatabase.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

static const uint32 s_UIVersion = 1;
static const uint32 s_UIFlagModal = 1;
static const uint32 s_UIFlagUseSafeArea = 2;

struct UIValueKind_t
{
	enum Enum
	{
		Bool,
		Int32,
		Float,
		String,
		Color,
		Vec2,
		Vec4,
		Guid,
		Vec3,
		Count
	};
};

struct UIValue_t
{
	UIValueKind_t::Enum m_Kind;
	CFixedString m_String;
	AssetGUID_t m_GUID;
	float32 m_Floats[4];
	int32 m_Int;
	bool m_Bool;

	UIValue_t() :
		m_Kind(UIValueKind_t::Int32),
		m_Int(0),
		m_Bool(false)
	{
		for (int32 i = 0; i < 4; i++)
		{
			m_Floats[i] = 0.0f;
		}
	}
};

struct UIPropertyData_t
{
	CFixedString m_Name;
	UIValue_t m_Value;
};

struct UIWidgetData_t
{
	CFixedString m_TypeName;
	CFixedString m_Name;
	CUtlVector<UIPropertyData_t> m_Properties;
	int32 m_Depth;
	bool m_HasName;

	UIWidgetData_t() :
		m_Depth(0),
		m_HasName(false)
	{
	}
};

struct UILayoutData_t
{
	CUtlVector<UIWidgetData_t> m_Widgets;
	bool m_IsModal;
	bool m_IsUseSafeArea;

	UILayoutData_t() :
		m_IsModal(false),
		m_IsUseSafeArea(false)
	{
	}
};

#endif // UI_LAYOUT_DATA_H
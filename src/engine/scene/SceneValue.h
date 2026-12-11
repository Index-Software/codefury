//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENE_VALUE_H
#define SCENE_VALUE_H

#pragma once

#include "platform.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

struct SceneValueType_t
{
	enum Enum
	{
		Null,
		Bool,
		Int,
		Float,
		String,
		Array
	};
};

struct SceneValueElement_t
{
	CFixedString m_String;
	SceneValueType_t::Enum m_Type;
	float32 m_Float;
	int32 m_Int;
	bool m_Bool;

	SceneValueElement_t() :
		m_String(),
		m_Type(SceneValueType_t::Null),
		m_Float(0.0f),
		m_Int(0),
		m_Bool(false)
	{
	}
};

struct SceneValue_t : SceneValueElement_t
{
	CUtlVector<SceneValueElement_t> m_Elements;
};

#endif // SCENE_VALUE_H
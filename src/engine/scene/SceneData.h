//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENE_DATA_H
#define SCENE_DATA_H

#pragma once

#include "platform.h"
#include "scene/SceneValue.h"
#include "utils/AssetDatabase.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

static const uint32 s_SceneVersion = 3;
static const uint32 s_MaxSceneArrayCount = 256;

struct ScenePropertyData_t
{
	SceneValue_t m_Value;
	CFixedString m_Name;
};

struct SceneComponentData_t
{
	CFixedString m_TypeName;
	CUtlVector<ScenePropertyData_t> m_Properties;
};

struct SceneEntityData_t
{
	CFixedString m_Name;
	CUtlVector<SceneComponentData_t> m_Components;
	int32 m_ParentIndex;

	SceneEntityData_t() :
		m_ParentIndex(-1)
	{
	}
};

struct SceneData_t
{
	AssetGUID_t m_SkyboxGUID;
	CUtlVector<SceneEntityData_t> m_Entities;

	bool HasParentCycle() const;
};

#endif // SCENE_DATA_H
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

static const uint32 s_SceneVersion = 6;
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

struct SceneFog_t
{
	float32 m_R;
	float32 m_G;
	float32 m_B;
	float32 m_Density;
	float32 m_HeightFalloff;
	float32 m_Height;
	float32 m_StartDistance;
	float32 m_MaxOpacity;

	SceneFog_t() :
		m_R(0.6f),
		m_G(0.7f),
		m_B(0.8f),
		m_Density(0.0f),
		m_HeightFalloff(0.0f),
		m_Height(0.0f),
		m_StartDistance(0.0f),
		m_MaxOpacity(1.0f)
	{
	}
};

struct SceneWind_t
{
	float32 m_DirectionX;
	float32 m_DirectionZ;
	float32 m_Strength;
	float32 m_Speed;

	SceneWind_t() :
		m_DirectionX(1.0f),
		m_DirectionZ(0.0f),
		m_Strength(0.0f),
		m_Speed(1.0f)
	{
	}
};

struct SceneData_t
{
	AssetGUID_t m_SkyboxGUID;
	SceneFog_t m_Fog;
	SceneWind_t m_Wind;
	CUtlVector<SceneEntityData_t> m_Entities;
	bool m_HasFog;
	bool m_HasWind;

	SceneData_t() :
		m_HasFog(false),
		m_HasWind(false)
	{
	}

	bool HasParentCycle() const;
};

#endif // SCENE_DATA_H
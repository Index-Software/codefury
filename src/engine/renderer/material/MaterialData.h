//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MATERIAL_DATA_H
#define MATERIAL_DATA_H

#pragma once

#include <string.h>

#include "platform.h"
#include "renderer/RenderQueue.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

static const uint16 s_MaterialVersion = 2;
static const int32 s_MaterialMaxProperties = 32;
static const int32 s_MaterialMaxTextures = 6;
static const int32 s_MaterialMaxStringLength = 255;
static const uint8 s_MaterialMaxTextureSlots = 6;

struct MaterialFlags_t
{
	enum Enum
	{
		Additive = 1
	};
};

struct MaterialPropertyType_t
{
	enum Enum
	{
		Float = 1,
		Vector = 2
	};
};

struct MaterialTextureSlot_t
{
	enum Enum
	{
		BaseColor = 0,
		Normal = 1,
		MetalRough = 2,
		Emission = 3
	};
};

struct MaterialPropertyData_t
{
	CFixedString m_Name;
	float32 m_Value[4];
	uint8 m_Type;

	MaterialPropertyData_t() :
		m_Type(uint8(MaterialPropertyType_t::Float))
	{
		memset(m_Value, 0, sizeof(m_Value));
	}
};

struct MaterialTextureData_t
{
	CFixedString m_Path;
	uint8 m_Slot;

	MaterialTextureData_t() :
		m_Slot(uint8(MaterialTextureSlot_t::BaseColor))
	{
	}
};

struct MaterialData_t
{
	CFixedString m_Shader;
	CUtlVector<MaterialPropertyData_t> m_Properties;
	CUtlVector<MaterialTextureData_t> m_Textures;
	uint8 m_Queue;
	uint8 m_Cull;
	uint8 m_Flags;

	MaterialData_t() :
		m_Queue(uint8(RenderQueue_t::Opaque)),
		m_Cull(uint8(CullMode_t::Back)),
		m_Flags(0)
	{
	}
};

#endif // MATERIAL_DATA_H
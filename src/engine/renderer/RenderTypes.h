//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef RENDERTYPES_H
#define RENDERTYPES_H

#pragma once

#include "renderer/Renderer.h"
#include "renderer/ShadowCascade.h"
#include "shaders/ShaderConstants.h"
#include "mathsfury/Vector3d.h"

struct RenderQueue_t
{
	enum Enum
	{
		Background = 4,
		Opaque = 8,
		Cutoff = 16,
		Transparent = 20,
		Overlay = 24
	};
};

struct Light_t
{
	CColor m_Color;
	CVector3 m_Position;
	CVector3d m_WorldPosition;
	CVector3 m_Direction;
	float32 m_Intensity;
	float32 m_Radius;
	float32 m_ShadowCenterOffset;
	float32 m_ShadowDistance;
	float32 m_ShadowOrthoSize;
	float32 m_ShadowNearPlane;
	float32 m_ShadowFarPlane;
	float32 m_ShadowResolution;
	float32 m_ShadowStrength;
	float32 m_ShadowBias;
	int32 m_ShadowCascadeCount;
	ShadowCascadeSplits_t m_ShadowCascadeSplits;
	int32 m_Type;

	Light_t() :
		m_Color(1.0f, 1.0f, 1.0f),
		m_Position(0.0f, 0.0f, 0.0f),
		m_WorldPosition(0.0, 0.0, 0.0),
		m_Direction(0.0f, -1.0f, 0.0f),
		m_Intensity(1.0f),
		m_Radius(10.0f),
		m_ShadowCenterOffset(30.0f),
		m_ShadowDistance(50.0f),
		m_ShadowOrthoSize(0.0f),
		m_ShadowNearPlane(-100.0f),
		m_ShadowFarPlane(300.0f),
		m_ShadowResolution(4096.0f),
		m_ShadowStrength(1.0f),
		m_ShadowBias(0.001f),
		m_ShadowCascadeCount(0),
		m_Type(0)
	{
	}
};

struct Fog_t
{
	CColor m_Color;
	float32 m_Density;
	float32 m_HeightFalloff;
	float32 m_Height;
	float32 m_StartDistance;
	float32 m_MaxOpacity;

	Fog_t() :
		m_Color(0.6f, 0.7f, 0.8f),
		m_Density(0.0f),
		m_HeightFalloff(0.0f),
		m_Height(0.0f),
		m_StartDistance(0.0f),
		m_MaxOpacity(1.0f)
	{
	}
};

struct Wind_t
{
	float32 m_DirectionX;
	float32 m_DirectionZ;
	float32 m_Strength;
	float32 m_Speed;

	Wind_t() :
		m_DirectionX(1.0f),
		m_DirectionZ(0.0f),
		m_Strength(0.0f),
		m_Speed(1.0f)
	{
	}
};

struct AmbientOcclusion_t
{
	float32 m_Intensity;
	float32 m_Radius;
	float32 m_DirectStrength;

	AmbientOcclusion_t() :
		m_Intensity(0.0f),
		m_Radius(1.0f),
		m_DirectStrength(0.25f)
	{
	}
};

namespace TonemappingMode_t
{
	enum Enum
	{
		None = 0,
		ACES = 1
	};
}

struct ColorAdjustments_t
{
	int32 m_Tonemapping;
	float32 m_PostExposure;
	float32 m_AmbientIntensity;

	ColorAdjustments_t() :
		m_Tonemapping(TonemappingMode_t::None),
		m_PostExposure(0.0f),
		m_AmbientIntensity(1.0f)
	{
	}
};

struct LightContext_t
{
	Light_t m_Lights[CF_MAX_LIGHTS];
	int32 m_Count;

	LightContext_t() :
		m_Count(0)
	{
	}
};

#endif // RENDERTYPES_H
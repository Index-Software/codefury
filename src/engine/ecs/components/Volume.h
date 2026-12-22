//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef VOLUME_H
#define VOLUME_H

#pragma once

#include "ecs/EntityComponent.h"
#include "WrenBind.h"

class CVolume : public CEntityComponent
{
public:
	CVolume() WREN_CONSTRUCTOR("init new()") :
		m_AmbientOcclusionIntensity(0.0f),
		m_AmbientOcclusionRadius(1.0f),
		m_AmbientOcclusionDirectStrength(0.25f),
		m_IsGlobal(true)
	{
	}

	virtual ~CVolume() CF_OVERRIDE
	{
	}

	static void RegisterSchema();

	virtual const char* TypeName() const CF_OVERRIDE
	{
		return "CVolume";
	}

	void SetIsGlobal(bool isGlobal) WREN_BIND("setIsGlobal(_)")
	{
		m_IsGlobal = isGlobal;
	}

	bool IsGlobal() const WREN_BIND("isGlobal")
	{
		return m_IsGlobal;
	}

	void SetAmbientOcclusionIntensity(float32 intensity)
		WREN_BIND("setAmbientOcclusionIntensity(_)")
	{
		m_AmbientOcclusionIntensity = intensity;
	}

	float32 GetAmbientOcclusionIntensity() const
		WREN_BIND("getAmbientOcclusionIntensity")
	{
		return m_AmbientOcclusionIntensity;
	}

	void SetAmbientOcclusionRadius(float32 radius)
		WREN_BIND("setAmbientOcclusionRadius(_)")
	{
		m_AmbientOcclusionRadius = radius;
	}

	float32 GetAmbientOcclusionRadius() const
		WREN_BIND("getAmbientOcclusionRadius")
	{
		return m_AmbientOcclusionRadius;
	}

	void SetAmbientOcclusionDirectStrength(float32 strength)
		WREN_BIND("setAmbientOcclusionDirectStrength(_)")
	{
		m_AmbientOcclusionDirectStrength = strength;
	}

	float32 GetAmbientOcclusionDirectStrength() const
		WREN_BIND("getAmbientOcclusionDirectStrength")
	{
		return m_AmbientOcclusionDirectStrength;
	}
private:
	float32 m_AmbientOcclusionIntensity;
	float32 m_AmbientOcclusionRadius;
	float32 m_AmbientOcclusionDirectStrength;
	bool m_IsGlobal;
};

#endif // VOLUME_H
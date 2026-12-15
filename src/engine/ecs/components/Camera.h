//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CAMERA_H
#define CAMERA_H

#pragma once

#include "mathsfury/Maths.h"
#include "ecs/EntityComponent.h"
#include "utils/Color.h"
#include "WrenBind.h"

struct AntialiasingMode_t
{
	enum Enum
	{
		None,
		FastApproximateAntialiasing,
		SubpixelMorphologicalAntialiasing
	};
};

class CCamera : public CEntityComponent
{
public:
	CCamera() WREN_CONSTRUCTOR("init new()") :
		m_WorldBasis(),
		m_WorldPosition(),
		m_BackgroundColor(0.1f, 0.1f, 0.1f, 1.0f),
		m_FOV(45.0f),
		m_Aspect(1.0f),
		m_NearPlane(0.1f),
		m_FarPlane(100.0f),
		m_MSAASampleCount(0),
		m_Antialiasing(AntialiasingMode_t::None)
	{
	}

	virtual ~CCamera() CF_OVERRIDE
	{
	}

	static void RegisterSchema();

	virtual const char* TypeName() const CF_OVERRIDE
	{
		return "CCamera";
	}

	void SetPerspective(
		float32 fov,
		float32 aspect,
		float32 nearPlane,
		float32 farPlane) WREN_BIND("setPerspective(_,_,_,_)");
	CVector3d GetWorldPosition() const WREN_BIND("getPosition")
	{
		return m_WorldPosition;
	}

	CVector3 GetForward() const
	{
		return CMaths::Normalise(CVector3(
			m_WorldBasis.m_Data[8],
			m_WorldBasis.m_Data[9],
			m_WorldBasis.m_Data[10]));
	}

	CVector3 GetUp() const
	{
		return CMaths::Normalise(CVector3(
			m_WorldBasis.m_Data[4],
			m_WorldBasis.m_Data[5],
			m_WorldBasis.m_Data[6]));
	}

	CVector3 GetRight() const
	{
		return CMaths::Normalise(CVector3(
			-m_WorldBasis.m_Data[0],
			-m_WorldBasis.m_Data[1],
			-m_WorldBasis.m_Data[2]));
	}

	void SetWorldState(const CMatrix4& basis, const CVector3d& position)
	{
		m_WorldBasis = basis;
		m_WorldPosition = position;
	}

	float32 GetAspect() const WREN_BIND("getAspect")
	{
		return m_Aspect;
	}

	void SetAspect(float32 aspect) WREN_BIND("setAspect(_)")
	{
		m_Aspect = aspect;
	}

	float32 GetFOV() const WREN_BIND("getFOV")
	{
		return m_FOV;
	}

	float32 GetNearPlane() const WREN_BIND("getNearPlane")
	{
		return m_NearPlane;
	}

	float32 GetFarPlane() const WREN_BIND("getFarPlane")
	{
		return m_FarPlane;
	}

	void GetFrustumSliceSphere(
		float32 nearDepth,
		float32 farDepth,
		CVector3& outCenter,
		float32& outRadius) const;

	void SetAntialiasing(AntialiasingMode_t::Enum mode)
		WREN_BIND("setAntialiasing(_)")
	{
		m_Antialiasing = mode;
	}

	AntialiasingMode_t::Enum GetAntialiasing() const
		WREN_BIND("getAntialiasing")
	{
		return m_Antialiasing;
	}

	void SetMSAASampleCount(int32 sampleCount)
		WREN_BIND("setMSAASampleCount(_)")
	{
		m_MSAASampleCount = sampleCount;
	}

	int32 GetMSAASampleCount() const WREN_BIND("getMSAASampleCount")
	{
		return m_MSAASampleCount;
	}

	void SetBackgroundColor(const CColor& color)
		WREN_BIND("setBackgroundColor(_)")
	{
		m_BackgroundColor = color;
	}

	const CColor& GetBackgroundColor() const WREN_BIND("getBackgroundColor")
	{
		return m_BackgroundColor;
	}

	CMatrix4 GetViewMatrix() const WREN_BIND("getViewMatrix");
	CMatrix4 GetProjectionMatrix() const WREN_BIND("getProjectionMatrix");
	CMatrix4 GetViewProjectionMatrix() const
		WREN_BIND("getViewProjectionMatrix");
private:
	CMatrix4 m_WorldBasis;
	CVector3d m_WorldPosition;
	CColor m_BackgroundColor;

	float32 m_FOV;
	float32 m_Aspect;
	float32 m_NearPlane;
	float32 m_FarPlane;
	int32 m_MSAASampleCount;
	AntialiasingMode_t::Enum m_Antialiasing;
};

#endif // CAMERA_H
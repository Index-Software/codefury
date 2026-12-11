//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TRANSFORM_H
#define TRANSFORM_H

#pragma once

#include "ecs/EntityComponent.h"
#include "mathsfury/Maths.h"
#include "WrenBind.h"

class CTransform : public CEntityComponent
{
public:
	CTransform() WREN_CONSTRUCTOR("init new()") :
		m_Scale(1.0f, 1.0f, 1.0f),
		m_WorldFrame(0),
		m_RecomputeStamp(0),
		m_ConsumedParentID(0),
		m_ConsumedParentStamp(0),
		m_HasWorldMatrix(false)
	{
	}

	static void RegisterSchema();

	virtual const char* TypeName() const CF_OVERRIDE
	{
		return "CTransform";
	}

	CMatrix4 m_WorldMatrix;
	CVector3 m_Position;
	CVector3 m_Rotation;
	CVector3 m_Scale;
	CVector3 m_CachedPosition;
	CVector3 m_CachedRotation;
	CVector3 m_CachedScale;
	uint32 m_WorldFrame;
	uint32 m_RecomputeStamp;
	uint32 m_ConsumedParentID;
	uint32 m_ConsumedParentStamp;
	bool m_HasWorldMatrix;

	CMatrix4 GetMatrix() const WREN_BIND("getMatrix")
	{
		CMatrix4 rotX = CMaths::Rotate(
			CMatrix4(1.0f),
			-m_Rotation.m_X,
			CVector3(1.0f, 0.0f, 0.0f));
		CMatrix4 rotY = CMaths::Rotate(
			CMatrix4(1.0f),
			m_Rotation.m_Y,
			CVector3(0.0f, 1.0f, 0.0f));
		CMatrix4 rotZ = CMaths::Rotate(
			CMatrix4(1.0f),
			m_Rotation.m_Z,
			CVector3(0.0f, 0.0f, 1.0f));

		CMatrix4 rotationMatrix = rotY * rotX * rotZ;

		return rotationMatrix.ToTransformMatrix(m_Position, m_Scale);
	}

	CMatrix4 GetWorldMatrix() const WREN_BIND("getWorldMatrix")
	{
		return m_HasWorldMatrix ? m_WorldMatrix : GetMatrix();
	}

	void SetWorldMatrix(const CMatrix4& matrix)
	{
		m_WorldMatrix = matrix;
		m_HasWorldMatrix = true;
	}

	CVector3 GetWorldPosition() const WREN_BIND("getWorldPosition")
	{
		CMatrix4 worldMatrix = GetWorldMatrix();

		return CVector3(
			worldMatrix.m_Data[12],
			worldMatrix.m_Data[13],
			worldMatrix.m_Data[14]);
	}

	CVector3 GetForward() const WREN_BIND("getForward")
	{
		CMatrix4 worldMatrix = GetWorldMatrix();

		return CMaths::Normalise(CVector3(
			worldMatrix.m_Data[8],
			worldMatrix.m_Data[9],
			worldMatrix.m_Data[10]));
	}

	CVector3 GetUp() const WREN_BIND("getUp")
	{
		CMatrix4 worldMatrix = GetWorldMatrix();

		return CMaths::Normalise(CVector3(
			worldMatrix.m_Data[4],
			worldMatrix.m_Data[5],
			worldMatrix.m_Data[6]));
	}

	CVector3 GetRight() const WREN_BIND("getRight")
	{
		CMatrix4 worldMatrix = GetWorldMatrix();

		return CMaths::Normalise(CVector3(
			-worldMatrix.m_Data[0],
			-worldMatrix.m_Data[1],
			-worldMatrix.m_Data[2]));
	}

	const CVector3& GetPosition() const WREN_BIND("getPosition")
	{
		return m_Position;
	}

	void SetPosition(const CVector3& v) WREN_BIND("setPosition(_)")
	{
		m_Position = v;
		m_HasWorldMatrix = false;
	}

	const CVector3& GetRotation() const WREN_BIND("getRotation")
	{
		return m_Rotation;
	}

	void SetRotation(const CVector3& v) WREN_BIND("setRotation(_)")
	{
		m_Rotation = v;
		m_HasWorldMatrix = false;
	}

	const CVector3& GetScale() const WREN_BIND("getScale")
	{
		return m_Scale;
	}

	void SetScale(const CVector3& v) WREN_BIND("setScale(_)")
	{
		m_Scale = v;
		m_HasWorldMatrix = false;
	}

	void LookAt(
		const CVector3& target,
		const CVector3& up = CVector3(0.0f, 1.0f, 0.0f))
		WREN_BIND("lookAt(_,_)")
		WREN_BIND_FWD("lookAt(_)", "WrenFwd_CTransform_LookAt")
	{
		CVector3 forward = target - m_Position;
		if (forward.LengthSq() < 1e-12f)
		{
			return;
		}

		forward = CMaths::Normalise(forward);

		CVector3 upHint = up.LengthSq() < 1e-12f
			? CVector3(0.0f, 1.0f, 0.0f)
			: CMaths::Normalise(up);
		if (CMaths::Abs(CMaths::Dot(forward, upHint)) > 0.9999f)
		{
			upHint = CVector3(0.0f, 0.0f, 1.0f);

			if (CMaths::Abs(forward.m_Z) > 0.9f)
			{
				upHint = CVector3(1.0f, 0.0f, 0.0f);
			}
		}

		CVector3 right = CMaths::Normalise(CMaths::Cross(forward, upHint));
		CVector3 basisUp = CMaths::Cross(right, forward);

		float32 pitch = -CMaths::ASin(
			CMaths::Clamp(forward.m_Y, -1.0f, 1.0f)) *
			CMaths::Rad2Deg;
		float32 yaw = 0.0f;
		float32 roll = 0.0f;
		float32 horizontalSq =
			forward.m_X * forward.m_X + forward.m_Z * forward.m_Z;
		if (horizontalSq > 1e-12f)
		{
			yaw = CMaths::ATan2(-forward.m_X, forward.m_Z) *
				CMaths::Rad2Deg;
			roll = CMaths::ATan2(right.m_Y, basisUp.m_Y) *
				CMaths::Rad2Deg;
		}
		else if (forward.m_Y > 0.0f)
		{
			yaw = CMaths::ATan2(basisUp.m_X, -basisUp.m_Z) *
				CMaths::Rad2Deg;
		}
		else
		{
			yaw = CMaths::ATan2(-basisUp.m_X, basisUp.m_Z) *
				CMaths::Rad2Deg;
		}

		m_Rotation = CVector3(pitch, yaw, roll);
		m_HasWorldMatrix = false;
	}
};

#endif // TRANSFORM_H
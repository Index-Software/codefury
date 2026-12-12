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

	CMatrix4 m_WorldBasis;
	CVector3d m_WorldPosition;
	CVector3d m_Position;
	CVector3 m_Rotation;
	CVector3 m_Scale;
	CVector3d m_CachedPosition;
	CVector3 m_CachedRotation;
	CVector3 m_CachedScale;
	uint32 m_WorldFrame;
	uint32 m_RecomputeStamp;
	uint32 m_ConsumedParentID;
	uint32 m_ConsumedParentStamp;
	bool m_HasWorldMatrix;

	CMatrix4 GetBasisMatrix() const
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

		return rotationMatrix.ToTransformMatrix(
			CVector3(0.0f, 0.0f, 0.0f),
			m_Scale);
	}

	CMatrix4 GetMatrix() const WREN_BIND("getMatrix")
	{
		CMatrix4 matrix = GetBasisMatrix();
		matrix.m_Data[12] = float32(m_Position.m_X);
		matrix.m_Data[13] = float32(m_Position.m_Y);
		matrix.m_Data[14] = float32(m_Position.m_Z);

		return matrix;
	}

	CMatrix4 GetWorldMatrix() const WREN_BIND("getWorldMatrix")
	{
		CMatrix4 matrix = GetWorldBasis();
		const CVector3d& position =
			m_HasWorldMatrix ? m_WorldPosition : m_Position;
		matrix.m_Data[12] = float32(position.m_X);
		matrix.m_Data[13] = float32(position.m_Y);
		matrix.m_Data[14] = float32(position.m_Z);

		return matrix;
	}

	CMatrix4 GetRelativeWorldMatrix(const CVector3d& origin) const
	{
		CMatrix4 matrix = GetWorldMatrix();
		const CVector3d relative = GetWorldPosition() - origin;
		matrix.m_Data[12] = float32(relative.m_X);
		matrix.m_Data[13] = float32(relative.m_Y);
		matrix.m_Data[14] = float32(relative.m_Z);

		return matrix;
	}

	CMatrix4 GetWorldBasis() const
	{
		return m_HasWorldMatrix ? m_WorldBasis : GetBasisMatrix();
	}

	void SetWorldState(const CMatrix4& basis, const CVector3d& position)
	{
		m_WorldBasis = basis;
		m_WorldPosition = position;
		m_HasWorldMatrix = true;
	}

	CVector3d GetWorldPosition() const WREN_BIND("getWorldPosition")
	{
		return m_HasWorldMatrix ? m_WorldPosition : m_Position;
	}

	CVector3 GetForward() const WREN_BIND("getForward")
	{
		CMatrix4 basis = GetWorldBasis();

		return CMaths::Normalise(CVector3(
			basis.m_Data[8],
			basis.m_Data[9],
			basis.m_Data[10]));
	}

	CVector3 GetUp() const WREN_BIND("getUp")
	{
		CMatrix4 basis = GetWorldBasis();

		return CMaths::Normalise(CVector3(
			basis.m_Data[4],
			basis.m_Data[5],
			basis.m_Data[6]));
	}

	CVector3 GetRight() const WREN_BIND("getRight")
	{
		CMatrix4 basis = GetWorldBasis();

		return CMaths::Normalise(CVector3(
			-basis.m_Data[0],
			-basis.m_Data[1],
			-basis.m_Data[2]));
	}

	const CVector3d& GetPosition() const WREN_BIND("getPosition")
	{
		return m_Position;
	}

	void SetPosition(const CVector3d& v)
		WREN_BIND_FWD("setPosition(_)", "WrenFwd_CTransform_SetPosition")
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
		const CVector3d& target,
		const CVector3& up = CVector3(0.0f, 1.0f, 0.0f))
		WREN_BIND_FWD("lookAt(_,_)", "WrenFwd_CTransform_LookAt2")
		WREN_BIND_FWD("lookAt(_)", "WrenFwd_CTransform_LookAt")
	{
		const CVector3d delta = target - m_Position;
		if (delta.LengthSq() < 1e-24)
		{
			return;
		}

		CVector3 forward = CMaths::Normalise(delta.ToVector3());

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

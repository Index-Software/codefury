//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "FreeCamera.h"
#include "ecs/components/Transform.h"
#include "input/Input.h"
#include "utils/Time.h"
#include "mathsfury/Maths.h"
#include <math.h>

static const float32 s_LookSpeed = 0.1f;

CFreeCamera::CFreeCamera()
	: m_Position(0.0, 5.0, 9.33)
	, m_Yaw(180.0f)
	, m_Pitch(0.0f)
	, m_Speed(20.0f)
{
}

CFreeCamera::~CFreeCamera()
{
}

void CFreeCamera::Update(
	CTransform& transform,
	IInput* pInput,
	float32 deltaTime)
{
	if (!pInput)
	{
		return;
	}

	float32 lookX = pInput->GetLookX();
	float32 lookY = pInput->GetLookY();
	float32 moveX = pInput->GetMoveX();
	float32 moveY = pInput->GetMoveY();

	m_Yaw += lookX * CMaths::Rad2Deg * s_LookSpeed;
	m_Pitch -= lookY * CMaths::Rad2Deg * s_LookSpeed;
	m_Pitch = CMaths::Clamp(m_Pitch, -89.0f, 89.0f);

	float32 cosYaw = cosf(m_Yaw * CMaths::Deg2Rad);
	float32 sinYaw = sinf(m_Yaw * CMaths::Deg2Rad);
	float32 cosPitch = cosf(m_Pitch * CMaths::Deg2Rad);
	float32 sinPitch = sinf(m_Pitch * CMaths::Deg2Rad);

	CVector3 forward(-sinYaw * cosPitch, sinPitch, cosYaw * cosPitch);
	forward = CMaths::Normalise(forward);
	CVector3 right = CMaths::Normalise(
		CMaths::Cross(forward, CVector3(0.0f, 1.0f, 0.0f)));

	m_Position += CVector3d(right * moveX * m_Speed * deltaTime);
	m_Position += CVector3d(forward * moveY * m_Speed * deltaTime);

	transform.SetPosition(m_Position);
	transform.LookAt(
		m_Position + CVector3d(forward),
		CVector3(0.0f, 1.0f, 0.0f));
}

void CFreeCamera::SetFromTransform(const CTransform& transform)
{
	m_Position = transform.GetPosition();

	CVector3 forward = transform.GetForward();
	m_Pitch = CMaths::ASin(
		CMaths::Clamp(forward.m_Y, -1.0f, 1.0f)) *
		CMaths::Rad2Deg;
	if (CMaths::Abs(forward.m_Y) < 0.9999f)
	{
		m_Yaw = CMaths::ATan2(-forward.m_X, forward.m_Z) *
			CMaths::Rad2Deg;
	}
}

void CFreeCamera::SetPosition(const CVector3d& position)
{
	m_Position = position;
}

void CFreeCamera::SetRotation(const CVector3& rotation)
{
	m_Pitch = -rotation.m_X;
	m_Yaw = rotation.m_Y;
}

void CFreeCamera::SetSpeed(float32 speed)
{
	m_Speed = speed;
}

CVector3d CFreeCamera::GetPosition() const
{
	return m_Position;
}

CVector3 CFreeCamera::GetRotation() const
{
	return CVector3(-m_Pitch, m_Yaw, 0.0f);
}
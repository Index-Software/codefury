//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Camera.h"
#include "scene/SceneComponentRegistry.h"
#include <math.h>

SCENE_REGISTER_COMPONENT(CCamera);

template<>
struct ScenePropertyTraits_t<AntialiasingMode_t::Enum> :
	ScenePropertyRange_t<
		AntialiasingMode_t::None,
		AntialiasingMode_t::SubpixelMorphologicalAntialiasing>
{
	static bool From(
		const SceneValue_t& value,
		AntialiasingMode_t::Enum& outValue)
	{
		if (value.m_Type != SceneValueType_t::Int ||
			value.m_Int < Min ||
			value.m_Int > Max)
		{
			return false;
		}

		outValue = static_cast<AntialiasingMode_t::Enum>(value.m_Int);

		return true;
	}
};

void CCamera::RegisterSchema()
{
	const SceneComponentProperty_t properties[] =
	{
		SceneComponentProperty_t(
			"backgroundColor",
			&CCamera::m_BackgroundColor),
		SceneComponentProperty_t("position", &CCamera::m_Position),
		SceneComponentProperty_t("target", &CCamera::m_Target),
		SceneComponentProperty_t("up", &CCamera::m_Up),
		SceneComponentProperty_t("fov", &CCamera::m_FOV),
		SceneComponentProperty_t("aspect", &CCamera::m_Aspect),
		SceneComponentProperty_t("nearPlane", &CCamera::m_NearPlane),
		SceneComponentProperty_t("farPlane", &CCamera::m_FarPlane),
		SceneComponentProperty_t(
			"msaaSampleCount",
			&CCamera::m_MSAASampleCount),
		SceneComponentProperty_t("antialiasing", &CCamera::m_Antialiasing),
	};
	CSceneComponentRegistry::Register<CCamera>("Camera", properties);
}

void CCamera::SetPerspective(
	float32 fov,
	float32 aspect,
	float32 nearPlane,
	float32 farPlane)
{
	m_FOV = fov;
	m_Aspect = aspect;
	m_NearPlane = nearPlane;
	m_FarPlane = farPlane;
}

void CCamera::SetPosition(const CVector3& position)
{
	m_Position = position;
}

void CCamera::LookAt(const CVector3& target, const CVector3& up)
{
	m_Target = target;
	m_Up = up;
}

void CCamera::SetRotation(const CVector3& rotation)
{
	float32 pitchRad = rotation.m_X * CMaths::Deg2Rad;
	float32 yawRad = rotation.m_Y * CMaths::Deg2Rad;
	float32 rollRad = rotation.m_Z * CMaths::Deg2Rad;

	CVector3 forward;
	forward.m_X = cosf(yawRad) * cosf(pitchRad);
	forward.m_Y = sinf(pitchRad);
	forward.m_Z = sinf(yawRad) * cosf(pitchRad);
	forward = CMaths::Normalise(forward);

	CVector3 right = CMaths::Normalise(
		CMaths::Cross(forward, CVector3(0.0f, 1.0f, 0.0f)));

	CVector3 up = CMaths::Normalise(CMaths::Cross(right, forward));

	if (rollRad != 0.0f)
	{
		CMatrix4 rollMatrix = CMaths::Rotate(CMatrix4(1.0f), rollRad, forward);

		CVector4 upVector4(up.m_X, up.m_Y, up.m_Z, 0.0f);
		CVector4 upRotated = rollMatrix * upVector4;

		up = CMaths::Normalise(
			CVector3(upRotated.m_X, upRotated.m_Y, upRotated.m_Z));
	}

	CVector3 target = m_Position + forward;

	LookAt(target, up);
}

void CCamera::GetFrustumSliceSphere(
	float32 nearDepth,
	float32 farDepth,
	CVector3& outCenter,
	float32& outRadius) const
{
	const float32 tanHalfFOV = CMaths::Tan(m_FOV * 0.5f * CMaths::Deg2Rad);
	const float32 tanHalfDiagonal =
		CMaths::Sqrt(1.0f + m_Aspect * m_Aspect) * tanHalfFOV;
	const float32 tanHalfDiagonalSq = tanHalfDiagonal * tanHalfDiagonal;
	const float32 depthSum = farDepth + nearDepth;
	const float32 depthDiff = farDepth - nearDepth;
	const CVector3 forward = CMaths::Normalise(m_Target - m_Position);

	if (tanHalfDiagonalSq >= depthDiff / depthSum)
	{
		outCenter = m_Position + forward * farDepth;
		outRadius = farDepth * tanHalfDiagonal;

		return;
	}

	const float32 centerDepth =
		0.5f * depthSum * (1.0f + tanHalfDiagonalSq);
	outCenter = m_Position + forward * centerDepth;
	outRadius = 0.5f * CMaths::Sqrt(
		depthDiff * depthDiff +
		2.0f * (farDepth * farDepth + nearDepth * nearDepth) *
			tanHalfDiagonalSq +
		depthSum * depthSum * tanHalfDiagonalSq * tanHalfDiagonalSq);
}

CMatrix4 CCamera::GetViewMatrix() const
{
	return CMaths::LookAt(m_Position, m_Target, m_Up);
}

CMatrix4 CCamera::GetProjectionMatrix() const
{
	return CMaths::Perspective(m_FOV, m_Aspect, m_NearPlane, m_FarPlane);
}

CMatrix4 CCamera::GetViewProjectionMatrix() const
{
	return GetProjectionMatrix() * GetViewMatrix();
}
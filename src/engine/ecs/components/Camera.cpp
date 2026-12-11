//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Camera.h"
#include "scene/SceneComponentRegistry.h"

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
		SceneComponentProperty_t("fov", &CCamera::m_FOV),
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
	const CVector3 position = GetPosition();
	const CVector3 forward = GetForward();

	if (tanHalfDiagonalSq >= depthDiff / depthSum)
	{
		outCenter = position + forward * farDepth;
		outRadius = farDepth * tanHalfDiagonal;

		return;
	}

	const float32 centerDepth =
		0.5f * depthSum * (1.0f + tanHalfDiagonalSq);
	outCenter = position + forward * centerDepth;
	outRadius = 0.5f * CMaths::Sqrt(
		depthDiff * depthDiff +
		2.0f * (farDepth * farDepth + nearDepth * nearDepth) *
			tanHalfDiagonalSq +
		depthSum * depthSum * tanHalfDiagonalSq * tanHalfDiagonalSq);
}

CMatrix4 CCamera::GetViewMatrix() const
{
	const CVector3 position = GetPosition();

	return CMaths::LookAt(position, position + GetForward(), GetUp());
}

CMatrix4 CCamera::GetProjectionMatrix() const
{
	return CMaths::Perspective(m_FOV, m_Aspect, m_NearPlane, m_FarPlane);
}

CMatrix4 CCamera::GetViewProjectionMatrix() const
{
	return GetProjectionMatrix() * GetViewMatrix();
}
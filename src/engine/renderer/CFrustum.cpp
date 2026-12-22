//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "CFrustum.h"
#include "renderer/DrawCommand.h"
#include "renderer/Renderable.h"
#include "config/ConfigVar.h"
#include "mathsfury/Matrix4.h"
#include "mathsfury/Maths.h"
#include "mathsfury/Vector4.h"

static CConfigVar s_rFrustumCulling(
	"r_frustumculling",
	true,
	ConfigVarNone);

static CVector3 TransformCenter(
	const CMatrix4& model,
	const CVector3& localCenter)
{
	const CVector4 center = model * CVector4(
		localCenter.m_X,
		localCenter.m_Y,
		localCenter.m_Z,
		1.0f);

	return CVector3(center.m_X, center.m_Y, center.m_Z);
}

static CVector3 ScaleExtentByRotation(
	const CMatrix4& model,
	const CVector3& localExtent)
{
	const float32 extentX = localExtent.m_X;
	const float32 extentY = localExtent.m_Y;
	const float32 extentZ = localExtent.m_Z;

	const float32 scaledX = CMaths::Abs(model.m_Data[0]) * extentX +
		CMaths::Abs(model.m_Data[4]) * extentY +
		CMaths::Abs(model.m_Data[8]) * extentZ;
	const float32 scaledY = CMaths::Abs(model.m_Data[1]) * extentX +
		CMaths::Abs(model.m_Data[5]) * extentY +
		CMaths::Abs(model.m_Data[9]) * extentZ;
	const float32 scaledZ = CMaths::Abs(model.m_Data[2]) * extentX +
		CMaths::Abs(model.m_Data[6]) * extentY +
		CMaths::Abs(model.m_Data[10]) * extentZ;

	return CVector3(scaledX, scaledY, scaledZ);
}

CFrustum::CFrustum(
	IRenderer& renderer,
	const CMatrix4& viewProjection,
	const CVector3d& renderOrigin) :
	m_RenderOrigin(renderOrigin),
	m_pRenderer(&renderer),
	m_IsCullingEnabled(s_rFrustumCulling.GetBool())
{
	if (m_IsCullingEnabled)
	{
		renderer.ExtractFrustumPlanes(viewProjection, m_FrustumPlanes);
	}
}

bool CFrustum::IsVisible(const CDrawCommand& drawCommand) const
{
	if (!m_IsCullingEnabled)
	{
		return true;
	}

	CMatrix4 model;
	CVector3 localCenter;
	CVector3 localExtent;
	if (!drawCommand.GetBounds(
		m_RenderOrigin,
		model,
		localCenter,
		localExtent))
	{
		return false;
	}

	const CVector3 center = TransformCenter(model, localCenter);
	const CVector3 extent = ScaleExtentByRotation(model, localExtent);

	return m_pRenderer->TestAABBFrustum(
		center,
		extent,
		m_FrustumPlanes);
}
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "MainLightShadowPass.h"
#include "renderer/RenderQueue.h"
#include "renderer/RenderItem.h"
#include "ecs/components/Camera.h"
#include "ecs/components/Light.h"
#include "mathsfury/Maths.h"

static const float32 s_FallbackShadowHalfSize = 100.0f;
static const float32 s_MinShadowDepthRange = 0.01f;

static float64 SnapToTexel(float64 value, float64 texelSize)
{
	return round(value / texelSize) * texelSize;
}

static float64 DotD(const CVector3d& a, const CVector3& b)
{
	return a.m_X * float64(b.m_X) + a.m_Y * float64(b.m_Y) +
		a.m_Z * float64(b.m_Z);
}

static CVector3d SnapToTexelGrid(
	const CVector3d& center,
	const CVector3& direction,
	const CVector3& up,
	float64 texelSize)
{
	const CVector3 lightRight = CMaths::Normalise(CMaths::Cross(direction, up));
	const CVector3 lightUp = CMaths::Cross(lightRight, direction);
	const float64 centerX = DotD(center, lightRight);
	const float64 centerY = DotD(center, lightUp);

	return center +
		CVector3d(lightRight) * (SnapToTexel(centerX, texelSize) - centerX) +
		CVector3d(lightUp) * (SnapToTexel(centerY, texelSize) - centerY);
}

static CMatrix4 BuildLightSpaceMatrix(
	const Light_t& dirLight,
	const CCamera* pCamera,
	float32 shadowMapSize,
	const CVector3d& renderOrigin)
{
	CVector3 center = CVector3(0.0f, 0.0f, 0.0f);
	float32 halfSize = dirLight.m_ShadowOrthoSize;
	float32 eyeDistance = dirLight.m_ShadowDistance * 0.5f;
	float32 farPlane = dirLight.m_ShadowFarPlane;

	if (halfSize > 0.0f)
	{
		if (pCamera)
		{
			center = pCamera->GetForward() * dirLight.m_ShadowCenterOffset;
		}
	}
	else if (pCamera)
	{
		const float32 nearDepth = pCamera->GetNearPlane();
		const float32 farDepth = CMaths::Max(
			CMaths::Min(pCamera->GetFarPlane(), dirLight.m_ShadowDistance),
			nearDepth + s_MinShadowDepthRange);
		pCamera->GetFrustumSliceSphere(nearDepth, farDepth, center, halfSize);

		eyeDistance = halfSize;
		farPlane = CMaths::Min(farPlane, halfSize * 2.0f);
	}
	else
	{
		halfSize = s_FallbackShadowHalfSize;
	}

	const CVector3 direction = CMaths::Normalise(dirLight.m_Direction);
	CVector3 up = CVector3(0.0f, 1.0f, 0.0f);
	if (CMaths::Abs(direction.m_Y) > 0.999f)
	{
		up = CVector3(0.0f, 0.0f, 1.0f);
	}

	const CVector3d worldCenter = renderOrigin + CVector3d(center);
	const CVector3d snappedWorldCenter = SnapToTexelGrid(
		worldCenter,
		direction,
		up,
		float64(halfSize * 2.0f / shadowMapSize));
	center = (snappedWorldCenter - renderOrigin).ToVector3();

	const CMatrix4 lightView = CMaths::LookAt(
		center - direction * eyeDistance,
		center,
		up);
	const CMatrix4 lightProj = CMaths::Orthographic(
		-halfSize,
		halfSize,
		-halfSize,
		halfSize,
		dirLight.m_ShadowNearPlane,
		farPlane);

	return lightProj * lightView;
}

void CMainLightShadowPass::Render(
	RenderPassContext_t& context,
	CRenderQueueManager* pManager)
{
	if (!context.m_pShadowResources->HasMainShadow())
	{
		return;
	}

	int32 dirLightIndex = -1;
	for (int32 i = 0; i < context.m_pLightContext->m_Count; i++)
	{
		if (context.m_pLightContext->m_Lights[i].m_Type ==
			LightType_t::Directional && dirLightIndex == -1)
		{
			dirLightIndex = i;
		}
	}

	if (dirLightIndex != -1)
	{
		const Light_t& dirLight =
			context.m_pLightContext->m_Lights[dirLightIndex];

		context.m_LightSpaceMatrix = BuildLightSpaceMatrix(
			dirLight,
			context.m_pCamera,
			float32(context.m_pShadowResources->GetMainSize()),
			pManager->GetRenderOrigin());

		pManager->UpdateGlobalBuffers(
			context.m_LightSpaceMatrix,
			*context.m_pLightContext,
			&dirLight,
			false,
			-1,
			context.m_pCamera);

		context.m_pRenderer->SetRenderTarget(
			context.m_pShadowResources->GetMainRenderTarget());

		context.m_pRenderer->Clear(
			ClearDepth | ClearColor,
			CColor(1.0f, 1.0f, 1.0f, 1.0f),
			1.0f,
			0);

		if (!CShadowResources::IsEnabled())
		{
			return;
		}

		for (int32 i = 0; i < context.m_pQueues->Count(); i++)
		{
			RenderQueueEntry_t& queueEntry = (*context.m_pQueues)[i];
			if (queueEntry.m_QueueID == RenderQueue_t::Background ||
				queueEntry.m_QueueID >= RenderQueue_t::Transparent)
			{
				continue;
			}

			::SetDepthStencilForQueue(
				*context.m_pRenderer,
				queueEntry.m_QueueID);
			BlendState_t blendStateConfig;
			blendStateConfig.m_IsEnabled = false;
			context.m_pRenderer->SetBlendState(blendStateConfig);

			for (int32 j = 0; j < queueEntry.m_Items.Count(); j++)
			{
				const RenderItem_t& renderItem = queueEntry.m_Items[j];
				if (renderItem.m_pRenderable &&
					!renderItem.m_pRenderable->IsShadowCaster())
				{
					continue;
				}

				CMaterial* pMaterial = ::GetMaterialForRenderItem(
					renderItem,
					*context.m_pRenderer);
				CMaterial* pCastMaterial =
					context.m_pShadowResources->GetCastMaterialFor(
						pMaterial);
				if (!pCastMaterial)
				{
					continue;
				}

				::DrawRenderItem(
					renderItem,
					*context.m_pRenderer,
					*context.m_pConstantBuffers,
					context.m_LightSpaceMatrix,
					pManager->GetRenderOrigin(),
					pCastMaterial);
			}
		}
	}
}
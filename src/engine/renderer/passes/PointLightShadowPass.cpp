//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "PointLightShadowPass.h"
#include "renderer/RenderQueue.h"
#include "renderer/DrawCommand.h"
#include "renderer/CFrustum.h"
#include "renderer/material/Material.h"
#include "renderer/ShadowCache.h"
#include "renderer/ShadowLayout.h"
#include "ecs/components/Light.h"
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector4.h"
#include "mathsfury/Matrix4.h"
#include "mathsfury/Maths.h"
#include "config/ConfigVar.h"
#include <math.h>
#include <string.h>

static CConfigVar s_rShadowCache(
	"r_shadowcache",
	true,
	ConfigVarNone,
	"Reuse point shadows while nothing moves");

static const int32 s_ShadowCacheRedrawFrames = 60;

CPointLightShadowPass::CPointLightShadowPass() :
	m_RedrawFrames(0)
{
}

void CPointLightShadowPass::Render(RenderPassContext_t& context)
{
	if (!context.m_pShadowResources->HasPointShadow())
	{
		return;
	}

	if (context.m_CurrentLightIndex < 0 ||
		context.m_CurrentLightIndex >= context.m_pLightContext->m_Count)
	{
		return;
	}

	const Light_t& pointLight =
		context.m_pLightContext->m_Lights[context.m_CurrentLightIndex];
	const CVector3d& lightPos = pointLight.m_WorldPosition;
	const Viewport_t originalViewport = context.m_pRenderer->GetViewport();

	const bool isEnabled = CShadowResources::IsEnabled();
	if (!isEnabled)
	{
		return;
	}

	const CVector3d cameraPos = context.m_RenderOrigin;
	const CVector3d fadeOffsetPos = lightPos - cameraPos;

	if (m_ShadowCache.Update(context, lightPos, fadeOffsetPos))
	{
		m_RedrawFrames = s_ShadowCacheRedrawFrames;
	}

	if (m_RedrawFrames == 0 && s_rShadowCache.GetBool())
	{
		return;
	}

	if (m_RedrawFrames > 0)
	{
		m_RedrawFrames--;
	}

#ifdef CF_POINT_SHADOW_ATLAS
	context.m_pRenderer->SetRenderTarget(
		context.m_pShadowResources->GetPointRenderTarget());

	context.m_pRenderer->Clear(
		ClearDepth | ClearColor,
		CColor(1.0f, 1.0f, 1.0f, 1.0f),
		1.0f,
		0);
#endif // CF_POINT_SHADOW_ATLAS

	const CVector4 castFadeOffset(
		float32(fadeOffsetPos.m_X),
		float32(fadeOffsetPos.m_Y),
		float32(fadeOffsetPos.m_Z),
		0.0f);

	CVector3 targets[6] = {
		CVector3(1.0f, 0.0f, 0.0f),
		CVector3(-1.0f, 0.0f, 0.0f),
		CVector3(0.0f, 1.0f, 0.0f),
		CVector3(0.0f, -1.0f, 0.0f),
		CVector3(0.0f, 0.0f, 1.0f),
		CVector3(0.0f, 0.0f, -1.0f)
	};

	CVector3 ups[6] = {
		CVector3(0.0f, -1.0f, 0.0f),
		CVector3(0.0f, -1.0f, 0.0f),
		CVector3(0.0f, 0.0f, 1.0f),
		CVector3(0.0f, 0.0f, -1.0f),
		CVector3(0.0f, -1.0f, 0.0f),
		CVector3(0.0f, -1.0f, 0.0f)
	};

#ifdef CF_POINT_SHADOW_ATLAS
	const float32 faceFOV =
		2.0f * atanf(1.0f / s_PointShadowTileScale) * CMaths::Rad2Deg;
#else // !CF_POINT_SHADOW_ATLAS
	const float32 faceFOV = 90.0f;
#endif // !CF_POINT_SHADOW_ATLAS
	CMatrix4 lightProj = CMaths::Perspective(
		faceFOV,
		1.0f,
		float32(CF_POINT_SHADOW_NEAR_PLANE),
		float32(CF_POINT_SHADOW_FAR_PLANE));

	for (int32 face = 0; face < 6; face++)
	{
		CMatrix4 lightView = CMaths::LookAt(
			CVector3(0.0f, 0.0f, 0.0f),
			targets[face],
			ups[face]);
		CMatrix4 faceLightSpaceMatrix = lightProj * lightView;

		CFrustum frustum(
			*context.m_pRenderer,
			faceLightSpaceMatrix,
			lightPos);

		RenderPassContext_t faceContext = context;
		faceContext.m_LightSpaceMatrix = faceLightSpaceMatrix;
		context.m_pDrawContext->UpdateGlobalBuffers(
			faceContext,
			*context.m_pLightContext,
			CF_NULL,
			false,
			context.m_CurrentLightIndex);

#ifdef CF_POINT_SHADOW_ATLAS
		const float32 tileSize = float32(s_PointShadowTileSize);
		const float32 tileX =
			float32(face % s_PointShadowAtlasColumns) * tileSize;
		const float32 tileY =
			float32(face / s_PointShadowAtlasColumns) * tileSize;
		context.m_pRenderer->SetViewport(
			Viewport_t(tileX, tileY, tileSize, tileSize));
		context.m_pRenderer->SetScissor(
			Rect_t(
				int32(tileX),
				int32(tileY),
				int32(tileSize),
				int32(tileSize)));
#else // !CF_POINT_SHADOW_ATLAS
		context.m_pRenderer->SetRenderTarget(
			context.m_pShadowResources->GetPointRenderTarget(),
			face);

		context.m_pRenderer->Clear(
			ClearDepth | ClearColor,
			CColor(1.0f, 1.0f, 1.0f, 1.0f),
			1.0f,
			0);
#endif // !CF_POINT_SHADOW_ATLAS

		for (int32 i = 0; i < context.m_pQueues->Count(); i++)
		{
			RenderQueueEntry_t& queueEntry = (*context.m_pQueues)[i];
			if (!CShadowResources::IsShadowCasterQueue(queueEntry.m_QueueID))
			{
				continue;
			}

			context.m_pDrawContext->SetDepthStencilForQueue(
				*context.m_pRenderer,
				queueEntry.m_QueueID);
			BlendState_t blendStateConfig;
			blendStateConfig.m_IsEnabled = false;
			context.m_pRenderer->SetBlendState(blendStateConfig);

			for (int32 j = 0; j < queueEntry.m_Commands.Count(); j++)
			{
				const CDrawCommand& drawCommand = queueEntry.m_Commands[j];
				if (drawCommand.IsInstanced())
				{
					continue;
				}

				if (!frustum.IsVisible(drawCommand))
				{
					continue;
				}

				if (drawCommand.m_pRenderable &&
					!drawCommand.m_pRenderable->IsPointShadowCaster())
				{
					continue;
				}

				CMaterial* pMaterial = drawCommand.GetMaterial(
					*context.m_pRenderer);
				CMaterial* pCastMaterial =
					context.m_pShadowResources->GetCastMaterialFor(
						pMaterial,
						false);
				if (!pCastMaterial)
				{
					continue;
				}

				if (pCastMaterial->GetShader().IsValid() &&
					strcmp(
						pCastMaterial->GetShader()->GetName(),
						"lighting/ShadowCastCutout") == 0)
				{
					pCastMaterial->SetVector(
						"CutoffFadeOffset",
						castFadeOffset);
				}

				context.m_pDrawContext->DrawCommand(
					drawCommand,
					*context.m_pRenderer,
					faceLightSpaceMatrix,
					lightPos,
					pCastMaterial);
			}
		}
	}

	context.m_pRenderer->SetViewport(originalViewport);
}
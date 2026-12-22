//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "MainLightShadowPass.h"
#include "renderer/RenderQueue.h"
#include "renderer/DrawCommand.h"
#include "renderer/CFrustum.h"
#include "ecs/components/Scatter.h"
#include "ecs/components/Camera.h"
#include "ecs/components/Light.h"
#include "mathsfury/Maths.h"
#include <math.h>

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
		const float32 nearDepth =
			CMaths::Max(pCamera->GetNearPlane(), s_MinShadowDepthRange);
		const float32 farDepth = CMaths::Max(
			CMaths::Min(pCamera->GetFarPlane(), dirLight.m_ShadowDistance),
			nearDepth + s_MinShadowDepthRange);
		pCamera->GetFrustumSliceSphere(nearDepth, farDepth, center, halfSize);

		eyeDistance = halfSize;
		farPlane = halfSize * 2.0f;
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

static void BuildCascadeMatrices(
	const Light_t& dirLight,
	const CCamera* pCamera,
	int32 cascadeCount,
	float32 shadowMapSize,
	uint32 tileSize,
	float32 splitLambda,
	float32 blend,
	const ShadowCascadeSplits_t& cascadeSplits,
	const CVector3d& renderOrigin,
	CMatrix4 outMatrices[4],
	ShadowCascade_t& outCascades)
{
	const float32 nearDepth =
		CMaths::Max(pCamera->GetNearPlane(), s_MinShadowDepthRange);
	const float32 totalFar = CMaths::Max(
		CMaths::Min(pCamera->GetFarPlane(), dirLight.m_ShadowDistance),
		nearDepth + s_MinShadowDepthRange);

	float32 splits[5];
	if (!CShadowResources::TryResolveCascadeSplits(
		cascadeSplits,
		cascadeCount,
		nearDepth,
		totalFar,
		splitLambda,
		splits))
	{
		splits[0] = nearDepth;
		splits[cascadeCount] = totalFar;
		for (int32 i = 1; i < cascadeCount; i++)
		{
			const float32 fraction = float32(i) / float32(cascadeCount);
			const float32 uniformSplit =
				nearDepth + (totalFar - nearDepth) * fraction;
			float32 logSplit = uniformSplit;
			if (nearDepth > 0.0f && totalFar > 0.0f)
			{
				logSplit = nearDepth * powf(totalFar / nearDepth, fraction);
			}

			float32 split = splitLambda * logSplit +
				(1.0f - splitLambda) * uniformSplit;
			split = CMaths::Max(split, splits[i - 1] + s_MinShadowDepthRange);
			split = CMaths::Min(split, totalFar);
			splits[i] = split;
		}
	}

	const CVector3 direction = CMaths::Normalise(dirLight.m_Direction);
	CVector3 up = CVector3(0.0f, 1.0f, 0.0f);
	if (CMaths::Abs(direction.m_Y) > 0.999f)
	{
		up = CVector3(0.0f, 0.0f, 1.0f);
	}

	const CVector3 lightRight =
		CMaths::Normalise(CMaths::Cross(direction, up));
	const CVector3 lightUp = CMaths::Cross(lightRight, direction);

	CVector3 centers[4];
	float32 radii[4];
	for (int32 i = 0; i < cascadeCount; i++)
	{
		CVector3 center;
		float32 radius;
		pCamera->GetFrustumSliceSphere(
			splits[i],
			splits[i + 1],
			center,
			radius);
		radius = CMaths::Max(radius, s_MinShadowDepthRange);

		const CVector3d worldCenter = renderOrigin + CVector3d(center);
		const CVector3d snappedWorldCenter = SnapToTexelGrid(
			worldCenter,
			direction,
			up,
			float64(radius * 2.0f / float32(tileSize)));
		centers[i] = (snappedWorldCenter - renderOrigin).ToVector3();
		radii[i] = radius;
	}

	const int32 baseIndex = cascadeCount - 1;
	const float32 farPlane = radii[baseIndex] * 2.0f;
	const CVector3 eyeBase =
		centers[baseIndex] - direction * radii[baseIndex];

	for (int32 i = 0; i < cascadeCount; i++)
	{
		const CVector3 centerDiff = centers[i] - centers[baseIndex];
		const float32 offsetX = centerDiff.Dot(lightRight);
		const float32 offsetY = centerDiff.Dot(lightUp);
		const CVector3 eye = eyeBase + lightRight * offsetX +
			lightUp * offsetY;
		const CMatrix4 lightView = CMaths::LookAt(eye, eye + direction, up);
		const CMatrix4 lightProj = CMaths::Orthographic(
			-radii[i],
			radii[i],
			-radii[i],
			radii[i],
			dirLight.m_ShadowNearPlane,
			farPlane);
		outMatrices[i] = lightProj * lightView;

		const float32 scale = radii[baseIndex] / radii[i];
		const float32 texelRatio = radii[i] / radii[baseIndex] *
			(shadowMapSize / float32(tileSize));
		outCascades.m_Scale[i] = CVector4(scale, scale, 1.0f, texelRatio);
		outCascades.m_Offset[i] = CVector4(
			0.5f * (1.0f - scale) - 0.5f * offsetX / radii[i],
			0.5f * (1.0f - scale) - 0.5f * offsetY / radii[i],
			0.0f,
			0.0f);
	}

	outCascades.m_Params = CVector4(
		float32(cascadeCount),
		float32(tileSize) / shadowMapSize,
		blend,
		1.5f / float32(tileSize));
}

static void AddCasterToBatch(
	const CDrawCommand& drawCommand,
	const CVector3d& renderOrigin,
	CMaterial* pSourceMaterial,
	CUtlVector<ShadowCasterBatch_t>& batches)
{
	DrawIndexedInstancesCommand_t command;
	if (!BuildIndexedInstancesCommand(drawCommand, command))
	{
		return;
	}

	for (int32 i = 0; i < batches.Count(); i++)
	{
		ShadowCasterBatch_t& batch = batches[i];
		if (batch.m_pScatter == drawCommand.m_pScatter &&
			batch.m_pMesh == drawCommand.m_pMesh &&
			batch.m_pSourceMaterial == pSourceMaterial)
		{
			batch.m_Commands.AddToTail(command);

			return;
		}
	}

	const int32 batchIndex = batches.Count();
	batches.SetCount(batchIndex + 1);

	ShadowCasterBatch_t& batch = batches[batchIndex];
	batch.m_Model = drawCommand.GetModelMatrix(renderOrigin);
	batch.m_Commands.RemoveAll();
	batch.m_pScatter = drawCommand.m_pScatter;
	batch.m_pMesh = drawCommand.m_pMesh;
	batch.m_pSourceMaterial = pSourceMaterial;
	batch.m_Commands.AddToTail(command);
}

static void FlushCasterBatches(
	RenderPassContext_t& context,
	const CMatrix4& lightSpaceMatrix,
	CUtlVector<ShadowCasterBatch_t>& batches)
{
	for (int32 i = 0; i < batches.Count(); i++)
	{
		const ShadowCasterBatch_t& batch = batches[i];
		CMaterial* pCastMaterial =
			context.m_pShadowResources->GetCastMaterialFor(
				batch.m_pSourceMaterial,
				CVector4(0.0f, 0.0f, 0.0f, 0.0f));
		if (!pCastMaterial)
		{
			continue;
		}

		context.m_pDrawContext->DrawInstances(
			batch.m_Commands,
			*batch.m_pMesh,
			batch.m_pScatter->GetInstanceBuffer(),
			*context.m_pRenderer,
			lightSpaceMatrix,
			batch.m_Model,
			pCastMaterial);
	}

	batches.RemoveAll();
}

static void DrawShadowCasters(
	RenderPassContext_t& context,
	const CMatrix4& lightSpaceMatrix,
	CUtlVector<ShadowCasterBatch_t>& batches)
{
	CFrustum frustum(
		*context.m_pRenderer,
		lightSpaceMatrix,
		context.m_RenderOrigin);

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
			if (drawCommand.m_pRenderable &&
				!drawCommand.m_pRenderable->IsShadowCaster())
			{
				continue;
			}

			if (drawCommand.m_pScatter &&
				!drawCommand.m_pScatter->GetCastShadows())
			{
				continue;
			}

			if (!frustum.IsVisible(drawCommand))
			{
				continue;
			}

			CMaterial* pMaterial = drawCommand.GetMaterial(
				*context.m_pRenderer);
			if (drawCommand.IsInstanced())
			{
				AddCasterToBatch(
					drawCommand,
					context.m_RenderOrigin,
					pMaterial,
					batches);

				continue;
			}

			CMaterial* pCastMaterial =
				context.m_pShadowResources->GetCastMaterialFor(
					pMaterial,
					CVector4(0.0f, 0.0f, 0.0f, 0.0f));
			if (!pCastMaterial)
			{
				continue;
			}

			context.m_pDrawContext->DrawCommand(
				drawCommand,
				*context.m_pRenderer,
				lightSpaceMatrix,
				context.m_RenderOrigin,
				pCastMaterial);
		}

		FlushCasterBatches(context, lightSpaceMatrix, batches);
	}
}

void CMainLightShadowPass::Render(RenderPassContext_t& context)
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
		const Viewport_t originalViewport =
			context.m_pRenderer->GetViewport();
		const uint32 atlasSize =
			context.m_pShadowResources->GetMainSize();
		int32 cascadeCount = CShadowResources::GetEffectiveCascadeCount(
			dirLight.m_ShadowCascadeCount);
		if (dirLight.m_ShadowOrthoSize > 0.0f || !context.m_pCamera)
		{
			cascadeCount = 1;
		}

		const uint32 tileSize =
			context.m_pShadowResources->GetCascadeTileSize(cascadeCount);
		CMatrix4 cascadeMatrices[4];

		if (cascadeCount > 1)
		{
			BuildCascadeMatrices(
				dirLight,
				context.m_pCamera,
				cascadeCount,
				float32(atlasSize),
				tileSize,
				CShadowResources::GetCascadeSplit(),
				CShadowResources::GetCascadeBlend(),
				dirLight.m_ShadowCascadeSplits,
				context.m_RenderOrigin,
				cascadeMatrices,
				context.m_Cascades);
			context.m_LightSpaceMatrix =
				cascadeMatrices[cascadeCount - 1];
		}
		else
		{
			cascadeCount = 1;
			context.m_Cascades = ShadowCascade_t();
			context.m_Cascades.m_Params = CVector4(
				1.0f,
				1.0f,
				CShadowResources::GetCascadeBlend(),
				0.0f);
			cascadeMatrices[0] = BuildLightSpaceMatrix(
				dirLight,
				context.m_pCamera,
				float32(atlasSize),
				context.m_RenderOrigin);
			context.m_LightSpaceMatrix = cascadeMatrices[0];

			context.m_pDrawContext->UpdateGlobalBuffers(
				context,
				*context.m_pLightContext,
				&dirLight,
				false,
				-1);
		}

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

		if (cascadeCount <= 1)
		{
			DrawShadowCasters(
				context,
				context.m_LightSpaceMatrix,
				m_CasterBatches);
			return;
		}

		for (int32 i = 0; i < cascadeCount; i++)
		{
			RenderPassContext_t cascadeContext = context;
			cascadeContext.m_LightSpaceMatrix = cascadeMatrices[i];
			context.m_pDrawContext->UpdateGlobalBuffers(
				cascadeContext,
				*context.m_pLightContext,
				&dirLight,
				false,
				-1);

			const float32 tileX = float32(i % 2) * float32(tileSize);
			const float32 tileY = float32(i / 2) * float32(tileSize);
			context.m_pRenderer->SetViewport(
				Viewport_t(
					tileX,
					tileY,
					float32(tileSize),
					float32(tileSize)));
			context.m_pRenderer->SetScissor(
				Rect_t(
					int32(tileX),
					int32(tileY),
					int32(tileSize),
					int32(tileSize)));

			DrawShadowCasters(
				context,
				cascadeMatrices[i],
				m_CasterBatches);
		}

		context.m_pRenderer->SetViewport(originalViewport);
		context.m_pRenderer->SetScissor(
			Rect_t(0, 0, int32(atlasSize), int32(atlasSize)));
	}
}
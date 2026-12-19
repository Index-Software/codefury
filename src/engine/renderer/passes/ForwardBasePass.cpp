//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ForwardBasePass.h"
#include "renderer/RenderQueue.h"
#include "shaders/ShaderBindings.h"
#include "renderer/DrawCommand.h"
#include "renderer/CFrustum.h"
#include "ecs/components/Light.h"
#include "renderer/material/Material.h"
#include "renderer/texture/Texture.h"

static void DrawCommands(
	const CUtlVector<const CDrawCommand*>& commands,
	RenderPassContext_t& context,
	CRenderQueueManager* pManager,
	bool isBlendEnabled,
	TextureHandle hShadowMapTexture)
{
	BlendState_t blendStateConfig;
	blendStateConfig.m_IsEnabled = isBlendEnabled;
	context.m_pRenderer->SetBlendState(blendStateConfig);

	for (int32 i = 0; i < commands.Count(); i++)
	{
		const CDrawCommand* pCommand = commands[i];
		CMaterial* pMaterial = pCommand->GetMaterial(
			*context.m_pRenderer);

		if (hShadowMapTexture != 0)
		{
			context.m_pRenderer->SetTexture(
				hShadowMapTexture,
				CF_BINDING_SHADOW_MAP,
				ShaderStageFragment,
				TextureWrapMode_t::ClampToEdge);
		}

		if (context.m_pGlobalEnvironmentMap)
		{
			context.m_pGlobalEnvironmentMap->Bind(CF_BINDING_GLOBAL_ENV_MAP);
		}

		context.m_pEnvironmentLighting->Bind();

		pManager->DrawCommand(
			*pCommand,
			*context.m_pRenderer,
			context.m_ViewProjection,
			pManager->GetRenderOrigin(),
			pMaterial);
	}
}

void CForwardBasePass::Render(
	RenderPassContext_t& context,
	CRenderQueueManager* pManager)
{
	context.m_pRenderer->SetRenderTarget(0);

	const Light_t* pDirLight = CF_NULL;
	for (int32 i = 0; i < context.m_pLightContext->m_Count; i++)
	{
		if (context.m_pLightContext->m_Lights[i].m_Type ==
			LightType_t::Directional)
		{
			pDirLight = &context.m_pLightContext->m_Lights[i];

			break;
		}
	}

	LightContext_t baseLightContext;
	baseLightContext.m_Count = 0;
	if (pDirLight)
	{
		baseLightContext.m_Lights[0] = *pDirLight;
		baseLightContext.m_Count = 1;
	}

	pManager->UpdateGlobalBuffers(
		context.m_LightSpaceMatrix,
		context.m_Cascades,
		baseLightContext,
		pDirLight,
		false,
		-1,
		context.m_pCamera);

	TextureHandle hShadowMapTexture =
		context.m_pShadowResources->GetMainTexture();

	CFrustum frustum(
		*context.m_pRenderer,
		context.m_ViewProjection,
		pManager->GetRenderOrigin());

	for (int32 i = 0; i < context.m_pQueues->Count(); i++)
	{
		RenderQueueEntry_t& queueEntry = (*context.m_pQueues)[i];
		CUtlVector<CDrawCommand>& commands = queueEntry.m_Commands;
		if (commands.IsEmpty())
		{
			continue;
		}

		CUtlVector<const CDrawCommand*> opaqueCommands;
		CUtlVector<const CDrawCommand*> transparentCommands;
		int32 queueID = queueEntry.m_QueueID;
		pManager->SetDepthStencilForQueue(*context.m_pRenderer, queueID);
		context.m_pRenderer->SetAlphaToCoverageEnabled(
			queueID == RenderQueue_t::Cutoff &&
			context.m_pRenderer->GetMSAASampleCount() > 1);

		for (int32 j = 0; j < commands.Count(); j++)
		{
			const CDrawCommand& drawCommand = commands[j];
			if (drawCommand.m_pScatter &&
				!frustum.IsVisible(drawCommand))
			{
				continue;
			}

			CMaterial* pMaterial = drawCommand.GetMaterial(
				*context.m_pRenderer);
			if (pMaterial && pMaterial->GetAlphaBlending())
			{
				transparentCommands.AddToTail(&drawCommand);
			}
			else
			{
				opaqueCommands.AddToTail(&drawCommand);
			}
		}

		DrawCommands(
			opaqueCommands,
			context,
			pManager,
			false,
			hShadowMapTexture);
		DrawCommands(
			transparentCommands,
			context,
			pManager,
			true,
			hShadowMapTexture);
	}

	context.m_pRenderer->SetAlphaToCoverageEnabled(false);
}
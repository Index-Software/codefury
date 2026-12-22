//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ShadowCache.h"
#include "renderer/RenderQueue.h"
#include "renderer/ShadowResources.h"
#include "renderer/DrawCommand.h"
#include "renderer/material/Material.h"
#include "renderer/texture/Texture.h"
#include "ecs/components/Transform.h"

CShadowCache::CShadowCache() :
	m_LightPos(0.0, 0.0, 0.0),
	m_CutoffFadeOffset(0.0, 0.0, 0.0),
	m_HasCutoffFadeCasters(false),
	m_hRenderTarget(0),
	m_IsCached(false)
{
}

bool CShadowCache::Update(
	const RenderPassContext_t& context,
	const CVector3d& lightPos,
	const CVector3d& fadeOffset)
{
	bool hasChanged = !m_IsCached ||
		m_hRenderTarget != context.m_pShadowResources->GetPointRenderTarget() ||
		m_LightPos != lightPos;

	m_IsCached = true;
	m_hRenderTarget = context.m_pShadowResources->GetPointRenderTarget();
	m_LightPos = lightPos;

	bool hasCutoffFadeCasters = false;
	int32 casterCount = 0;
	for (int32 i = 0; i < context.m_pQueues->Count(); i++)
	{
		const RenderQueueEntry_t& queueEntry = (*context.m_pQueues)[i];
		if (!CShadowResources::IsShadowCasterQueue(queueEntry.m_QueueID))
		{
			continue;
		}

		for (int32 j = 0; j < queueEntry.m_Commands.Count(); j++)
		{
			const CDrawCommand& drawCommand = queueEntry.m_Commands[j];
			if (drawCommand.IsInstanced())
			{
				continue;
			}

			if (drawCommand.m_pRenderable &&
				!drawCommand.m_pRenderable->IsPointShadowCaster())
			{
				continue;
			}

			CMatrix4 model(1.0f);
			if (drawCommand.m_pRenderable)
			{
				model = drawCommand.m_pRenderable->GetRelativeModelMatrix(
					lightPos);
			}
			else if (drawCommand.m_pTransform)
			{
				model = drawCommand.m_pTransform->GetRelativeWorldMatrix(
					lightPos);
			}
			else
			{
				model.m_Data[12] = float32(-lightPos.m_X);
				model.m_Data[13] = float32(-lightPos.m_Y);
				model.m_Data[14] = float32(-lightPos.m_Z);
			}

			if (casterCount == m_Casters.Count())
			{
				m_Casters.AddToTail(ShadowCaster_t());
			}

			CMaterial* pMaterial = drawCommand.GetMaterial(
				*context.m_pRenderer);
			CTexture* pTexture = pMaterial
				? pMaterial->GetTexture(
					MaterialTextureSlot_t::BaseColor).Get()
				: nullptr;
			const float32 cutoff = pMaterial
				? pMaterial->GetFloat("Cutoff", 0.5f)
				: 0.5f;
			const float32 cutoffFade = pMaterial
				? pMaterial->GetFloat("CutoffFade", 0.0f)
				: 0.0f;
			if (cutoffFade != 0.0f)
			{
				hasCutoffFadeCasters = true;
			}
			const CullMode_t::Enum cullMode = pMaterial
				? pMaterial->GetCullMode()
				: CullMode_t::Back;

			ShadowCaster_t& caster = m_Casters[casterCount];
			if (caster.m_pMesh != drawCommand.m_pMesh ||
				caster.m_pRenderable != drawCommand.m_pRenderable ||
				caster.m_pMaterial != pMaterial ||
				caster.m_pTexture != pTexture ||
				caster.m_Cutoff != cutoff ||
				caster.m_CutoffFade != cutoffFade ||
				caster.m_CullMode != cullMode ||
				caster.m_SubMeshIndex != drawCommand.m_SubMeshIndex ||
				caster.m_Model != model)
			{
				caster.m_Model = model;
				caster.m_pMesh = drawCommand.m_pMesh;
				caster.m_pRenderable = drawCommand.m_pRenderable;
				caster.m_pMaterial = pMaterial;
				caster.m_pTexture = pTexture;
				caster.m_Cutoff = cutoff;
				caster.m_CutoffFade = cutoffFade;
				caster.m_CullMode = cullMode;
				caster.m_SubMeshIndex = drawCommand.m_SubMeshIndex;
				hasChanged = true;
			}

			casterCount++;
		}
	}

	if (casterCount != m_Casters.Count())
	{
		m_Casters.SetCount(casterCount);
		hasChanged = true;
	}

	if ((m_HasCutoffFadeCasters || hasCutoffFadeCasters) &&
		m_CutoffFadeOffset != fadeOffset)
	{
		hasChanged = true;
	}

	m_HasCutoffFadeCasters = hasCutoffFadeCasters;
	m_CutoffFadeOffset = fadeOffset;

	return hasChanged;
}
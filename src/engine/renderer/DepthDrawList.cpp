//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "DepthDrawList.h"
#include "renderer/RenderQueue.h"
#include "renderer/CFrustum.h"
#include "ecs/components/Scatter.h"

void CDepthDrawList::Draw(
	RenderPassContext_t& context,
	const CMatrix4& viewProjection,
	DepthDrawFilter_t::Enum filter)
{
	CFrustum frustum(
		*context.m_pRenderer,
		viewProjection,
		context.m_RenderOrigin);

	const bool isShadowCasters =
		filter == DepthDrawFilter_t::ShadowCasters;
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
			if (isShadowCasters && drawCommand.m_pRenderable &&
				!drawCommand.m_pRenderable->IsShadowCaster())
			{
				continue;
			}

			if (isShadowCasters && drawCommand.m_pScatter &&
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
				AddToBatch(
					drawCommand,
					context.m_RenderOrigin,
					pMaterial);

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
				viewProjection,
				context.m_RenderOrigin,
				pCastMaterial);
		}

		FlushBatches(context, viewProjection);
	}
}

void CDepthDrawList::AddToBatch(
	const CDrawCommand& drawCommand,
	const CVector3d& renderOrigin,
	CMaterial* pSourceMaterial)
{
	DrawIndexedInstancesCommand_t command;
	if (!BuildIndexedInstancesCommand(drawCommand, command))
	{
		return;
	}

	for (int32 i = 0; i < m_Batches.Count(); i++)
	{
		DepthDrawBatch_t& batch = m_Batches[i];
		if (batch.m_pScatter == drawCommand.m_pScatter &&
			batch.m_pMesh == drawCommand.m_pMesh &&
			batch.m_pSourceMaterial == pSourceMaterial)
		{
			batch.m_Commands.AddToTail(command);

			return;
		}
	}

	const int32 batchIndex = m_Batches.Count();
	m_Batches.SetCount(batchIndex + 1);

	DepthDrawBatch_t& batch = m_Batches[batchIndex];
	batch.m_Model = drawCommand.GetModelMatrix(renderOrigin);
	batch.m_Commands.RemoveAll();
	batch.m_pScatter = drawCommand.m_pScatter;
	batch.m_pMesh = drawCommand.m_pMesh;
	batch.m_pSourceMaterial = pSourceMaterial;
	batch.m_Commands.AddToTail(command);
}

void CDepthDrawList::FlushBatches(
	RenderPassContext_t& context,
	const CMatrix4& viewProjection)
{
	for (int32 i = 0; i < m_Batches.Count(); i++)
	{
		const DepthDrawBatch_t& batch = m_Batches[i];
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
			viewProjection,
			batch.m_Model,
			pCastMaterial);
	}

	m_Batches.RemoveAll();
}
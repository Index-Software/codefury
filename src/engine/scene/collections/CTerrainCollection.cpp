//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/collections/CTerrainCollection.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Camera.h"
#include "ecs/components/Transform.h"
#include "terrain/CTerrain.h"
#include "renderer/material/Material.h"
#include "renderer/RenderItem.h"
#include "renderer/RenderQueue.h"
#include "dbg.h"

void CTerrainCollection::Collect(SceneCollectionContext_t& context)
{
	bool hasTerrain = false;
	Plane_t frustumPlanes[6];
	bool hasFrustumPlanes = false;
	for (int32 entityIndex = 0; entityIndex < context.m_Entities.Count(); entityIndex++)
	{
		uint32 hID = context.m_Entities[entityIndex];
		CTerrain* pTerrain = context.m_pRegistry->GetComponent<CTerrain>(hID);
		if (!pTerrain || !pTerrain->GetData())
		{
			continue;
		}

		if (hasTerrain)
		{
			if (!context.m_HasWarnedSecondTerrain)
			{
				Warning(
					"[CScene] Only one terrain per scene is supported, "
					"ignoring terrain on entity %u\n",
					hID);
				context.m_HasWarnedSecondTerrain = true;
			}

			continue;
		}
		hasTerrain = true;

		CTerrainData* pData = pTerrain->GetData();
		CTransform* pTransform = context.m_pRegistry->GetComponent<CTransform>(hID);
		const CVector3d terrainOrigin = pTransform
			? pTransform->GetWorldPosition()
			: CVector3d(0.0, 0.0, 0.0);
		pData->SetTerrainOrigin(terrainOrigin);
		if (!hasFrustumPlanes)
		{
			context.m_Renderer.ExtractFrustumPlanes(
				context.m_pCamera->GetViewProjectionMatrix(),
				frustumPlanes);
			hasFrustumPlanes = true;
		}

		const CUtlVector<TerrainSelection_t>& selections = pData->Select(
			context.m_CameraPos,
			terrainOrigin,
			frustumPlanes,
			pTerrain->GetColor());
		pData->BeginRenderables();
		for (int32 selectionIndex = 0;
			selectionIndex < selections.Count();
			selectionIndex++)
		{
			CTerrainNodeRenderable* pRenderable = pData->AcquireRenderable(
				selections[selectionIndex],
				terrainOrigin);
			if (!pRenderable)
			{
				continue;
			}

			RenderItem_t item(
				hID,
				pRenderable,
				selections[selectionIndex].m_SortKey);
			CMaterial* pMaterial = GetMaterialForRenderItem(item, context.m_Renderer);
			int32 queue = pMaterial
				? pMaterial->GetRenderQueue()
				: RenderQueue_t::Opaque;
			context.m_RenderQueueManager.AddItem(queue, item);
		}
	}
}
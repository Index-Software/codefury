//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/collections/CScatterCollection.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Scatter.h"
#include "ecs/components/Transform.h"
#include "ecs/components/Mesh.h"
#include "renderer/model/ModelData.h"
#include "renderer/material/Material.h"
#include "renderer/RenderItem.h"
#include "renderer/RenderQueue.h"
#include "debug/Profiler.h"

void CScatterCollection::Collect(SceneCollectionContext_t& context)
{
	{
		PROFILE_SCOPE("Scatter Items");
		for (int32 entityIndex = 0; entityIndex < context.m_Entities.Count(); entityIndex++)
		{
			uint32 hID = context.m_Entities[entityIndex];
			CScatter* pScatter = context.m_pRegistry
				? context.m_pRegistry->GetComponent<CScatter>(hID)
				: CF_NULL;
			if (!pScatter)
			{
				continue;
			}

			CTransform* pTransform =
				context.m_pRegistry->GetComponent<CTransform>(hID);
			pScatter->EnsureBuilt(context.m_Renderer, pTransform);
			CMesh* pMesh = pScatter->GetMesh();
			if (!pMesh || !pMesh->HasSubMeshes())
			{
				continue;
			}

			CModel* pModel = pMesh->GetData();
			if (!pModel)
			{
				continue;
			}

			const CUtlVector<SubMesh_t>& subMeshes = pMesh->GetSubMeshes();
			const ModelLod_t lod = pModel->GetLod(0);
			uint32 firstSubMesh = lod.m_FirstSubMesh;
			uint32 subMeshCount = lod.m_SubMeshCount;
			if (firstSubMesh > uint32(subMeshes.Count()))
			{
				firstSubMesh = uint32(subMeshes.Count());
			}
			if (subMeshCount > uint32(subMeshes.Count()) - firstSubMesh)
			{
				subMeshCount = uint32(subMeshes.Count()) - firstSubMesh;
			}

			for (int32 chunkIndex = 0;
				chunkIndex < pScatter->GetChunkCount();
				chunkIndex++)
			{
				const ScatterChunk_t* pChunk = pScatter->GetChunk(chunkIndex);
				if (!pChunk || pChunk->m_Count == 0)
				{
					continue;
				}

				const CVector3d cameraOffset = pChunk->m_Anchor - context.m_CameraPos;
				const float32 sortKey = float32(cameraOffset.LengthSq());
				for (uint32 i = firstSubMesh;
					i < firstSubMesh + subMeshCount;
					i++)
				{
					RenderItem_t item;
					item.m_pMesh = pMesh;
					item.m_pTransform = CF_NULL;
					item.m_pScatter = pScatter;
					item.m_SortKey = sortKey;
					item.m_hEntity = hID;
					item.m_SubMeshIndex = static_cast<int32>(i);
					item.m_ChunkIndex = chunkIndex;
					CMaterial* pMaterial =
						GetMaterialForRenderItem(item, context.m_Renderer);
					int32 queue = pMaterial ? pMaterial->GetRenderQueue() : 0;
					context.m_RenderQueueManager.AddItem(queue, item);
				}
			}
		}
	}
}
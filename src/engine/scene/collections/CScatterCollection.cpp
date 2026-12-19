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
#include "renderer/DrawCommand.h"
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
			pScatter->Update(context.m_Renderer, pTransform);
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

			CUtlVector<int32> subMeshMaterialsQueues;
			for (uint32 i = firstSubMesh;
				i < firstSubMesh + subMeshCount;
				i++)
			{
				CMaterial* pMaterial = pMesh->GetMaterialForSubMesh(
					static_cast<int32>(i),
					context.m_Renderer);
				subMeshMaterialsQueues.AddToTail(
					pMaterial ? pMaterial->GetRenderQueue() : 0);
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

				const CVector3d chunkWorldCenter =
					pChunk->m_Anchor + CVector3d(pChunk->m_Center);
				const CVector3d chunkOffset =
					chunkWorldCenter - context.m_CameraPos;
				const float32 chunkDistance = float32(chunkOffset.Length());
				const float32 drawDistance = pScatter->GetDrawDistance();
				if (drawDistance > 0.0f && chunkDistance > drawDistance)
				{
					continue;
				}

				const float32 boundingRadius =
					pMesh->GetAABBExtent().Length() * pChunk->m_MaxScale;
				const float32 screenSize = ScatterComputeScreenSize(
					boundingRadius,
					chunkDistance,
					context.m_TanHalfFOV,
					context.m_LodBias);
				pScatter->SelectChunkLod(chunkIndex, screenSize);

				const CVector3d cameraOffset = pChunk->m_Anchor - context.m_CameraPos;
				const float32 sortKey = float32(cameraOffset.LengthSq());
				for (uint32 i = firstSubMesh;
					i < firstSubMesh + subMeshCount;
					i++)
				{
					CDrawCommand command;
					command.m_pMesh = pMesh;
					command.m_pTransform = nullptr;
					command.m_pScatter = pScatter;
					command.m_SortKey = sortKey;
					command.m_hEntity = hID;
					command.m_SubMeshIndex = static_cast<int32>(i);
					command.m_ChunkIndex = chunkIndex;
					int32 queue = subMeshMaterialsQueues[i - firstSubMesh];
					context.m_RenderQueueManager.AddCommand(queue, command);
				}
			}
		}
	}
}
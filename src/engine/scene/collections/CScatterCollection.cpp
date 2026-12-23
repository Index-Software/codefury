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
#include "mathsfury/Maths.h"
#include "utils/Time.h"

static const float64 s_ScatterBuildSeconds = 0.001;

static float32 ScatterComputeScreenSize(
	float32 boundingRadius,
	float32 distance,
	float32 tanHalfFOV,
	float32 lodBias)
{
	if (tanHalfFOV <= 0.0f)
	{
		return 0.0f;
	}

	const float32 clampedDistance = distance > 0.001f ? distance : 0.001f;

	return boundingRadius / (clampedDistance * tanHalfFOV) * lodBias;
}

static float32 ScatterGetNearestDistance(
	const ScatterChunk_t& chunk,
	const CVector3d& offset,
	const CVector3& meshExtent)
{
	const float32 meshWidth =
		CMaths::Max(meshExtent.m_X, meshExtent.m_Z) * chunk.m_MaxScale;
	const float32 meshHeight = meshExtent.m_Y * chunk.m_MaxScale;
	const float32 offsets[3] =
	{
		float32(offset.m_X), float32(offset.m_Y), float32(offset.m_Z)
	};
	const float32 areas[3] =
	{
		chunk.m_Extent.m_X - meshWidth,
		chunk.m_Extent.m_Y - meshHeight,
		chunk.m_Extent.m_Z - meshWidth
	};
	float32 lengthSq = 0.0f;
	for (int32 i = 0; i < 3; i++)
	{
		const float32 distance = CMaths::Abs(offsets[i]);
		const float32 gap = CMaths::Max(
			distance - CMaths::Max(areas[i], 0.0f),
			0.0f);
		lengthSq += gap * gap;
	}

	return CMaths::Sqrt(lengthSq);
}

void CScatterCollection::Collect(SceneCollectionContext_t& context)
{
	const float64 deadline =
		CTime::GetTimeSinceStartup() + s_ScatterBuildSeconds;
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
			pScatter->Update(context.m_Renderer, pTransform, deadline);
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
					ScatterGetNearestDistance(
						*pChunk,
						chunkOffset,
						pMesh->GetAABBExtent()),
					context.m_TanHalfFOV,
					context.m_LodBias * pScatter->GetLodBias());
				const int32 lodIndex =
					pScatter->SelectChunkLod(chunkIndex, screenSize);
				const ModelLod_t lod = pModel->GetLod(lodIndex);
				uint32 firstSubMesh = lod.m_FirstSubMesh;
				uint32 subMeshCount = lod.m_SubMeshCount;
				if (firstSubMesh > uint32(subMeshes.Count()))
				{
					firstSubMesh = uint32(subMeshes.Count());
				}
				if (subMeshCount > uint32(subMeshes.Count()) - firstSubMesh)
				{
					subMeshCount =
						uint32(subMeshes.Count()) - firstSubMesh;
				}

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
					command.m_SubMeshIndex = static_cast<int32>(i);
					command.m_ChunkIndex = chunkIndex;
					CMaterial* pMaterial = pMesh->GetMaterialForSubMesh(
						static_cast<int32>(i),
						context.m_Renderer);
					int32 queue = pMaterial
						? pMaterial->GetRenderQueue()
						: 0;
					context.m_RenderQueueManager.AddCommand(queue, command);
				}
			}
		}
	}
}
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/collections/CMeshCollection.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Mesh.h"
#include "ecs/components/Transform.h"
#include "renderer/model/ModelData.h"
#include "renderer/material/Material.h"
#include "renderer/RenderItem.h"
#include "renderer/RenderQueue.h"
#include "mathsfury/Maths.h"

static float32 ComputeScreenSize(
	const CMesh& mesh,
	const CTransform* pTransform,
	const CVector3d& cameraPos,
	float32 tanHalfFOV)
{
	CMatrix4 worldMatrix(1.0f);
	const CVector3& modelCenter = mesh.GetAABBCenter();
	CVector3 worldCenter;
	if (pTransform)
	{
		worldMatrix = pTransform->GetRelativeWorldMatrix(cameraPos);
		const CVector4 worldCenter4 = worldMatrix * CVector4(
			modelCenter.m_X,
			modelCenter.m_Y,
			modelCenter.m_Z,
			1.0f);
		worldCenter = CVector3(
			worldCenter4.m_X,
			worldCenter4.m_Y,
			worldCenter4.m_Z);
	}
	else
	{
		worldCenter = (CVector3d(
			modelCenter.m_X,
			modelCenter.m_Y,
			modelCenter.m_Z) - cameraPos).ToVector3();
	}
	float32 maxScale = 0.0f;
	for (int32 i = 0; i < 3; i++)
	{
		float32 scaleSq = 0.0f;
		for (int32 j = 0; j < 3; j++)
		{
			const float32 component = worldMatrix.m_Data[i * 4 + j];
			scaleSq += component * component;
		}

		maxScale = CMaths::Max(maxScale, CMaths::Sqrt(scaleSq));
	}

	const float32 boundingRadius = mesh.GetAABBExtent().Length() * maxScale;
	const float32 distance = CMaths::Max(worldCenter.Length(), 0.001f);

	return boundingRadius / (distance * tanHalfFOV);
}

void CMeshCollection::Collect(SceneCollectionContext_t& context)
{
	for (int32 entityIndex = 0; entityIndex < context.m_Entities.Count(); entityIndex++)
	{
		uint32 hID = context.m_Entities[entityIndex];
		CMesh* pMesh = context.m_pRegistry->GetComponent<CMesh>(hID);
		if (!pMesh)
		{
			continue;
		}

		CTransform* pTransform = context.m_pRegistry->GetComponent<CTransform>(hID);

		CVector3d entityPosition = pTransform
			? pTransform->GetWorldPosition()
			: CVector3d(0.0, 0.0, 0.0);
		CVector3d cameraOffset = entityPosition - context.m_CameraPos;
		float32 sortKey = float32(cameraOffset.LengthSq());

		if (pMesh->HasSubMeshes())
		{
			const CUtlVector<SubMesh_t>& subMeshes = pMesh->GetSubMeshes();
			CModel* pModel = pMesh->GetData();
			int32 selectedLod = 0;
			if (pModel && pModel->GetLodCount() > 1 && context.m_HasValidFov)
			{
				const float32 screenSize = ComputeScreenSize(
					*pMesh,
					pTransform,
					context.m_CameraPos,
					context.m_TanHalfFOV) *
					context.m_LodBias;
				selectedLod = pModel->SelectLod(
					screenSize,
					pMesh->GetCurrentLod());
			}

			uint32 firstSubMesh = 0;
			uint32 subMeshCount = uint32(subMeshes.Count());
			if (pModel)
			{
				pMesh->SetCurrentLod(selectedLod);
				const ModelLod_t lod = pModel->GetLod(selectedLod);
				firstSubMesh = lod.m_FirstSubMesh;
				subMeshCount = lod.m_SubMeshCount;
				if (firstSubMesh > uint32(subMeshes.Count()))
				{
					firstSubMesh = uint32(subMeshes.Count());
				}
				if (subMeshCount >
					uint32(subMeshes.Count()) - firstSubMesh)
				{
					subMeshCount =
						uint32(subMeshes.Count()) - firstSubMesh;
				}
			}

			for (uint32 i = firstSubMesh;
				i < firstSubMesh + subMeshCount;
				i++)
			{
				RenderItem_t item(
					hID,
					pMesh,
					pTransform,
					sortKey,
					static_cast<int32>(i));
				CMaterial* pMaterial = GetMaterialForRenderItem(item, context.m_Renderer);
				int32 queue = pMaterial ? pMaterial->GetRenderQueue() : 0;
				context.m_RenderQueueManager.AddItem(queue, item);
			}
		}
		else
		{
			RenderItem_t item(hID, pMesh, pTransform, sortKey, -1);
			CMaterial* pMaterial = GetMaterialForRenderItem(item, context.m_Renderer);
			int32 queue = pMaterial ? pMaterial->GetRenderQueue() : 0;
			context.m_RenderQueueManager.AddItem(queue, item);
		}
	}
}
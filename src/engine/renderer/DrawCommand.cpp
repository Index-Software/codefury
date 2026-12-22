//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/DrawCommand.h"
#include "ecs/components/Mesh.h"
#include "ecs/components/Scatter.h"
#include "ecs/components/Transform.h"
#include "renderer/material/Material.h"
#include "renderer/RendererTypes.h"

CMaterial* CDrawCommand::GetMaterial(IRenderer& renderer) const
{
	if (m_pRenderable)
	{
		CMaterial* pMaterial = m_pRenderable->GetMaterial();

		return pMaterial ? pMaterial : GetDefaultMaterial(&renderer);
	}

	return m_pMesh->GetMaterialForSubMesh(
		m_SubMeshIndex,
		renderer);
}

CMatrix4 CDrawCommand::GetModelMatrix(const CVector3d& renderOrigin) const
{
	CMatrix4 model(1.0f);
	if (m_pRenderable)
	{
		model = m_pRenderable->GetRelativeModelMatrix(renderOrigin);
	}
	else if (m_pScatter)
	{
		const CVector3d entityRelative =
			m_pScatter->GetWorldPosition() - renderOrigin;

		model.m_Data[12] = float32(entityRelative.m_X);
		model.m_Data[13] = float32(entityRelative.m_Y);
		model.m_Data[14] = float32(entityRelative.m_Z);
	}
	else if (m_pTransform)
	{
		model = m_pTransform->GetRelativeWorldMatrix(renderOrigin);
	}

	return model;
}

bool CDrawCommand::GetBounds(
	const CVector3d& renderOrigin,
	CMatrix4& outBoundsModel,
	CVector3& outCenter,
	CVector3& outExtent) const
{
	if (m_pScatter)
	{
		const ScatterChunk_t* pChunk = m_pScatter->GetChunk(m_ChunkIndex);
		if (!pChunk)
		{
			return false;
		}

		const CVector3d relative = pChunk->m_Anchor - renderOrigin;
		outBoundsModel = CMatrix4(1.0f);
		outBoundsModel.m_Data[12] = float32(relative.m_X);
		outBoundsModel.m_Data[13] = float32(relative.m_Y);
		outBoundsModel.m_Data[14] = float32(relative.m_Z);
		outCenter = pChunk->m_Center;
		outExtent = pChunk->m_Extent;

		return true;
	}

	if (m_pRenderable)
	{
		outBoundsModel = m_pRenderable->GetRelativeModelMatrix(renderOrigin);
		m_pRenderable->GetLocalBounds(outCenter, outExtent);

		return true;
	}

	outBoundsModel = CMatrix4(1.0f);
	if (m_pTransform)
	{
		outBoundsModel = m_pTransform->GetRelativeWorldMatrix(renderOrigin);
	}
	outCenter = m_pMesh->GetAABBCenter();
	outExtent = m_pMesh->GetAABBExtent();

	return true;
}

bool BuildIndexedInstancesCommand(
	const CDrawCommand& drawCommand,
	DrawIndexedInstancesCommand_t& outCommand)
{
	if (!drawCommand.IsInstanced() || !drawCommand.m_pMesh ||
		!drawCommand.m_pMesh->HasSubMeshes() ||
		drawCommand.m_SubMeshIndex < 0 ||
		drawCommand.m_SubMeshIndex >=
			drawCommand.m_pMesh->GetSubMeshes().Count())
	{
		return false;
	}

	const ScatterChunk_t* pChunk =
		drawCommand.m_pScatter->GetChunk(drawCommand.m_ChunkIndex);
	if (!pChunk)
	{
		return false;
	}

	const SubMesh_t& subMesh =
		drawCommand.m_pMesh->GetSubMeshes()[drawCommand.m_SubMeshIndex];
	if (subMesh.m_IndexCount == 0 ||
		pChunk->m_Count == 0 ||
		!drawCommand.m_pMesh->GetIndexBuffer() ||
		!drawCommand.m_pScatter->GetInstanceBuffer())
	{
		return false;
	}

	outCommand.m_IndexCount = subMesh.m_IndexCount;
	outCommand.m_InstanceCount = pChunk->m_Count;
	outCommand.m_StartIndex = subMesh.m_IndexOffset;
	outCommand.m_BaseVertex = int32(subMesh.m_VertexOffset);
	outCommand.m_FirstInstance = pChunk->m_First;
	outCommand.m_VertexCount = subMesh.m_VertexCount;

	return true;
}
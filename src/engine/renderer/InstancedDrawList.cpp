//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "InstancedDrawList.h"
#include "renderer/DrawCommand.h"
#include "renderer/ConstantBuffers.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "ecs/components/Mesh.h"
#include "ecs/components/Scatter.h"
#include "dbg.h"

static bool BuildIndexedInstancesCommand(
	const CDrawCommand& drawCommand,
	DrawIndexedInstancesCommand_t& outCommand)
{
	if (!drawCommand.m_pScatter || !drawCommand.m_pMesh ||
		!drawCommand.m_pMesh->HasSubMeshes() ||
		drawCommand.m_SubMeshIndex < 0 ||
		drawCommand.m_SubMeshIndex >=
			int32(drawCommand.m_pMesh->GetSubMeshes().Count()))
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

void CInstancedDrawList::Add(
	const CDrawCommand& drawCommand,
	const CVector3d& renderOrigin,
	CMaterial* pMaterial)
{
	DrawIndexedInstancesCommand_t command;
	if (!BuildIndexedInstancesCommand(drawCommand, command))
	{
		return;
	}

	const BufferHandle hInstanceBuffer =
		drawCommand.m_pScatter->GetInstanceBuffer();

	for (int32 i = 0; i < m_Batches.Count(); i++)
	{
		InstancedDrawBatch_t& batch = m_Batches[i];
		if (batch.m_pMesh == drawCommand.m_pMesh &&
			batch.m_pMaterial == pMaterial &&
			batch.m_hInstanceBuffer == hInstanceBuffer)
		{
			batch.m_Commands.AddToTail(command);

			return;
		}
	}

	int32 batchIndex = m_Batches.Count();
	m_Batches.SetCount(batchIndex + 1);

	InstancedDrawBatch_t& batch = m_Batches[batchIndex];
	batch.m_Commands.RemoveAll();
	batch.m_pMesh = drawCommand.m_pMesh;
	batch.m_pMaterial = pMaterial;
	batch.m_hInstanceBuffer = hInstanceBuffer;
	batch.m_Model = drawCommand.GetModelMatrix(renderOrigin);
	batch.m_Commands.AddToTail(command);
}

void CInstancedDrawList::Draw(
	IRenderer& renderer,
	CConstantBuffers& constantBuffers,
	const CMatrix4& transform,
	bool isAddPass)
{
	for (int32 i = 0; i < m_Batches.Count(); i++)
	{
		InstancedDrawBatch_t& batch = m_Batches[i];
		CMesh* pMesh = batch.m_pMesh;
		if (!pMesh)
		{
			continue;
		}

		CMaterial* pShaderMaterial = batch.m_pMaterial;
		if (!pShaderMaterial || !pShaderMaterial->GetShader())
		{
			pShaderMaterial = GetDefaultMaterial(&renderer);
		}

		CShader* pShader = pShaderMaterial->GetShader();
		const ShaderProgramHandle hInstancedHandle = pShader
			? pShader->GetProgram(true, isAddPass)
			: 0;
		if (!hInstancedHandle)
		{
			const char* pShaderName = pShader ? pShader->GetName() : "";
			if (!HasWarnedShader(pShaderName))
			{
				Warning(
					"[CInstancedDrawList::Draw] "
					"Shader %s has no instanced variant, "
					"skipping instanced batch\n",
					pShaderName);
			}

			continue;
		}

		uint32 stride = pMesh->GetLayout().GetStride();
		if (stride == 0)
		{
			stride = 3 * sizeof(float32);
		}

		renderer.SetVertexBuffer(
			pMesh->GetVertexBuffer(),
			0,
			stride,
			0,
			&pMesh->GetLayout());
		renderer.SetIndexBuffer(pMesh->GetIndexBuffer(), 0);

		pShaderMaterial->Bind(
			renderer,
			constantBuffers,
			hInstancedHandle);

		constantBuffers.SetModel(
			renderer,
			transform * batch.m_Model,
			batch.m_Model);

		renderer.DrawIndexedInstances(
			batch.m_Commands.Base(),
			uint32(batch.m_Commands.Count()),
			batch.m_hInstanceBuffer,
			CScatter::GetInstanceLayout());
	}

	m_Batches.RemoveAll();
}
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "DrawContext.h"
#include "renderer/passes/RenderPass.h"
#include "renderer/DrawCommand.h"
#include "renderer/ShadowResources.h"
#include "renderer/ibl/EnvironmentLighting.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "ecs/components/Camera.h"
#include "ecs/components/Mesh.h"
#include "ecs/components/Scatter.h"
#include "dbg.h"
#include <string.h>

static bool HasTangentAttribute(const CVertexLayout& layout)
{
	const CUtlVector<VertexAttribute_t>& attributes = layout.GetAttributes();
	for (int32 i = 0; i < attributes.Count(); i++)
	{
		if (attributes[i].m_VertexSemantic == VertexSemantic_t::TexCoord1)
		{
			return true;
		}
	}

	return false;
}

static void DrawInstancedCommand(
	const CDrawCommand& drawCommand,
	IRenderer& renderer)
{
	if (!drawCommand.m_pScatter || !drawCommand.m_pMesh)
	{
		return;
	}

	const ScatterChunk_t* pChunk =
		drawCommand.m_pScatter->GetChunk(drawCommand.m_ChunkIndex);
	if (!pChunk || !drawCommand.m_pMesh->HasSubMeshes() ||
		drawCommand.m_SubMeshIndex < 0 ||
		drawCommand.m_SubMeshIndex >=
			int32(drawCommand.m_pMesh->GetSubMeshes().Count()))
	{
		return;
	}

	const SubMesh_t& subMesh =
		drawCommand.m_pMesh->GetSubMeshes()[drawCommand.m_SubMeshIndex];
	if (subMesh.m_IndexCount == 0 ||
		!drawCommand.m_pMesh->GetIndexBuffer() ||
		!drawCommand.m_pScatter->GetInstanceBuffer())
	{
		return;
	}

	const BufferHandle hInstanceBuffer =
		drawCommand.m_pScatter->GetInstanceBuffer();
	uint32 stride = drawCommand.m_pMesh->GetLayout().GetStride();
	if (stride == 0)
	{
		stride = 3 * sizeof(float32);
	}

	renderer.SetVertexBuffer(
		drawCommand.m_pMesh->GetVertexBuffer(),
		0,
		stride,
		0,
		&drawCommand.m_pMesh->GetLayout());
	renderer.SetIndexBuffer(
		drawCommand.m_pMesh->GetIndexBuffer(),
		0);
	renderer.DrawIndexedInstanced(
		subMesh.m_IndexCount,
		subMesh.m_IndexOffset,
		int32(subMesh.m_VertexOffset),
		subMesh.m_VertexCount,
		hInstanceBuffer,
		pChunk->m_First,
		pChunk->m_Count,
		CScatter::GetInstanceLayout());
}

static void DrawRenderableCommand(
	const CDrawCommand& drawCommand,
	IRenderer& renderer)
{
	drawCommand.m_pRenderable->Draw(renderer);
}

static void DrawMeshCommand(
	const CDrawCommand& drawCommand,
	IRenderer& renderer)
{
	if (drawCommand.m_SubMeshIndex >= 0 &&
		drawCommand.m_pMesh->HasSubMeshes())
	{
		const CUtlVector<SubMesh_t>& subMeshes =
			drawCommand.m_pMesh->GetSubMeshes();
		if (drawCommand.m_SubMeshIndex < subMeshes.Count())
		{
			const SubMesh_t& subMesh = subMeshes[drawCommand.m_SubMeshIndex];

			uint32 stride = drawCommand.m_pMesh->GetLayout().GetStride();
			if (stride == 0)
			{
				stride = 3 * sizeof(float32);
			}

			renderer.SetVertexBuffer(
				drawCommand.m_pMesh->GetVertexBuffer(),
				0,
				stride,
				0,
				&drawCommand.m_pMesh->GetLayout());

			if (subMesh.m_IndexCount > 0 &&
				drawCommand.m_pMesh->GetIndexBuffer())
			{
				renderer.SetIndexBuffer(
					drawCommand.m_pMesh->GetIndexBuffer(),
					0);

				renderer.DrawIndexed(
					subMesh.m_IndexCount,
					subMesh.m_IndexOffset,
					subMesh.m_VertexOffset);
			}
			else
			{
				renderer.Draw(subMesh.m_VertexCount, subMesh.m_VertexOffset);
			}
		}
	}
	else
	{
		drawCommand.m_pMesh->Draw(renderer);
	}
}

void CDrawContext::Init(IRenderer& renderer)
{
	m_ConstantBuffers.Init(renderer);
}

void CDrawContext::UpdateCamera(
	IRenderer& renderer,
	const CCamera* pCamera)
{
	m_ConstantBuffers.UpdateCamera(renderer, pCamera);
}

void CDrawContext::UpdateGlobalBuffers(
	const RenderPassContext_t& context,
	const LightContext_t& lights,
	const Light_t* pDirLight,
	bool isAddPass,
	int32 currentLightIndex)
{
	const float32 shadowMapResolution =
		float32(context.m_pShadowResources->GetMainSize());

	const float32 cameraY = context.m_pCamera
		? float32(context.m_pCamera->GetWorldPosition().m_Y)
		: 0.0f;
	m_ConstantBuffers.UpdateScene(
		*context.m_pRenderer,
		context.m_LightSpaceMatrix,
		pDirLight,
		shadowMapResolution,
		context.m_Cascades,
		*context.m_pFog,
		*context.m_pWind,
		cameraY);
	m_ConstantBuffers.UpdateLighting(
		*context.m_pRenderer,
		lights,
		*context.m_pEnvironmentLighting,
		isAddPass,
		currentLightIndex);
}

void CDrawContext::SetDepthStencilForQueue(
	IRenderer& renderer,
	int32 queueID,
	bool overrideDepthWrite) const
{
	DepthStencilState_t depthStencilState;
	if (queueID >= RenderQueue_t::Transparent)
	{
		depthStencilState.m_IsDepthTest = false;
		depthStencilState.m_IsDepthWrite = false;
	}
	else if (queueID >= RenderQueue_t::Cutoff)
	{
		depthStencilState.m_IsDepthTest = true;
		depthStencilState.m_IsDepthWrite = overrideDepthWrite ? false : true;
	}
	else if (queueID == RenderQueue_t::Background)
	{
		depthStencilState.m_IsDepthTest = true;
		depthStencilState.m_IsDepthWrite = false;
	}
	else
	{
		depthStencilState.m_IsDepthTest = true;
		depthStencilState.m_IsDepthWrite = overrideDepthWrite ? false : true;
	}

	renderer.SetDepthStencilState(depthStencilState);
}

void CDrawContext::DrawCommand(
	const CDrawCommand& drawCommand,
	IRenderer& renderer,
	const CMatrix4& transform,
	const CVector3d& renderOrigin,
	CMaterial* pMaterial,
	bool isAddPass)
{
	CMatrix4 model = drawCommand.GetModelMatrix(renderOrigin);

	CMaterial* pShaderMaterial = pMaterial;
	if (!pShaderMaterial && drawCommand.m_pRenderable)
	{
		pShaderMaterial = drawCommand.m_pRenderable->GetMaterial();
	}
	if (!pShaderMaterial || !pShaderMaterial->GetShader())
	{
		pShaderMaterial = GetDefaultMaterial(&renderer);
	}

	CMatrix4 mvp = transform * model;

	CShader* pShader = pShaderMaterial->GetShader();
	const bool isSkybox = pShader &&
		pShader->GetType() == ShaderType_t::Skybox;
	if (pShader && drawCommand.m_pMesh &&
		strstr(pShader->GetName(), "Normal") &&
		pShaderMaterial->GetTexture(
			MaterialTextureSlot_t::Normal).IsValid() &&
		!HasTangentAttribute(drawCommand.m_pMesh->GetLayout()) &&
		!HasWarnedShader(pShader->GetName()))
	{
		Warning(
			"[CDrawContext::DrawCommand] Shader %s needs tangents but the "
			"model has none, rebuild it with --tangents\n",
			pShader->GetName());
	}
	const bool isInstanced = drawCommand.IsInstanced();
	ShaderProgramHandle hProgram = pShader
		? pShader->GetProgram(isInstanced, isAddPass)
		: 0;
	if (isInstanced && !hProgram)
	{
		const char* pShaderName = pShader ? pShader->GetName() : "";
		if (!HasWarnedShader(pShaderName))
		{
			Warning(
				"[CDrawContext::DrawCommand] Shader %s has no instanced "
				"variant, skipping instanced command\n",
				pShaderName);
		}

		return;
	}

	pShaderMaterial->Bind(renderer, m_ConstantBuffers, hProgram);

	if (!isSkybox)
	{
		m_ConstantBuffers.SetModel(renderer, mvp, model);
	}

	if (isInstanced)
	{
		DrawInstancedCommand(drawCommand, renderer);
	}
	else if (drawCommand.m_pRenderable)
	{
		DrawRenderableCommand(drawCommand, renderer);
	}
	else
	{
		DrawMeshCommand(drawCommand, renderer);
	}
}

void CDrawContext::DrawCommands(
	const CUtlVector<const CDrawCommand*>& commands,
	IRenderer& renderer,
	const CMatrix4& transform,
	const CVector3d& renderOrigin,
	bool isAddPass,
	bool allowInstanceBatching)
{
	for (int32 i = 0; i < commands.Count(); i++)
	{
		const CDrawCommand* pCommand = commands[i];
		CMaterial* pMaterial = pCommand->GetMaterial(renderer);

		if (allowInstanceBatching && pCommand->IsInstanced())
		{
			m_InstancedDrawList.Add(*pCommand, renderOrigin, pMaterial);
			continue;
		}

		DrawCommand(
			*pCommand,
			renderer,
			transform,
			renderOrigin,
			pMaterial,
			isAddPass);
	}

	if (allowInstanceBatching)
	{
		m_InstancedDrawList.Draw(
			renderer,
			m_ConstantBuffers,
			transform,
			isAddPass);
	}
}
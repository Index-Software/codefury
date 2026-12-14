//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/RenderItem.h"
#include "RenderQueue.h"
#include "renderer/ConstantBuffers.h"
#include "ecs/components/Mesh.h"
#include "ecs/components/Scatter.h"
#include "ecs/components/Transform.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "renderer/texture/Texture.h"
#include "mathsfury/Maths.h"
#include "config/ConfigVar.h"
#include <string.h>

static CConfigVar s_rFrustumCulling(
	"r_frustumculling",
	true,
	ConfigVarNone);

static const CVertexLayout& GetScatterInstanceLayout()
{
	static CVertexLayout s_InstanceLayout;
	static bool s_IsInstanceLayoutBuilt = false;
	if (!s_IsInstanceLayoutBuilt)
	{
		s_InstanceLayout.AddAttribute(
			"instanceRow0",
			uint32(VertexFormat_t::Float4),
			0,
			VertexSemantic_t::TexCoord2);
		s_InstanceLayout.AddAttribute(
			"instanceRow1",
			uint32(VertexFormat_t::Float4),
			4 * sizeof(float32),
			VertexSemantic_t::TexCoord3);
		s_InstanceLayout.AddAttribute(
			"instanceRow2",
			uint32(VertexFormat_t::Float4),
			8 * sizeof(float32),
			VertexSemantic_t::TexCoord4);
		s_InstanceLayout.SetStride(12 * sizeof(float32));
		s_IsInstanceLayoutBuilt = true;
	}

	return s_InstanceLayout;
}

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

static bool HasWarnedShader(const char* pShaderName)
{
	static CUtlVector<CFixedString> s_WarnedShaders;
	const CFixedString shaderName(pShaderName ? pShaderName : "");
	for (int32 i = 0; i < s_WarnedShaders.Count(); i++)
	{
		if (s_WarnedShaders[i] == shaderName)
		{
			return true;
		}
	}

	s_WarnedShaders.AddToTail(shaderName);

	return false;
}

void SetDepthStencilForQueue(
	IRenderer& renderer,
	int32 queueID,
	bool overrideDepthWrite)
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

CMaterial* GetMaterialForRenderItem(
	const RenderItem_t& renderItem,
	IRenderer& renderer)
{
	CMaterial* pMaterial = CF_NULL;

	if (renderItem.m_pRenderable)
	{
		pMaterial = renderItem.m_pRenderable->GetMaterial();

		return pMaterial ? pMaterial : GetDefaultMaterial(&renderer);
	}

	if (renderItem.m_SubMeshIndex >= 0 &&
		renderItem.m_pMesh->HasSubMeshes())
	{
		const CUtlVector<SubMesh_t>& subMeshes =
			renderItem.m_pMesh->GetSubMeshes();
		if (renderItem.m_SubMeshIndex < subMeshes.Count())
		{
			pMaterial = renderItem.m_pMesh->GetMaterial(
				int32(subMeshes[renderItem.m_SubMeshIndex].m_MaterialSlot));
		}
	}

	if (!pMaterial)
	{
		const CUtlVector<CMaterial*>& materials =
			renderItem.m_pMesh->GetMaterials();
		pMaterial = materials.IsEmpty() ? CF_NULL : materials[0];
	}

	return pMaterial ? pMaterial : GetDefaultMaterial(&renderer);
}

void DrawRenderItem(
	const RenderItem_t& renderItem,
	IRenderer& renderer,
	CConstantBuffers& constantBuffers,
	const CMatrix4& viewProjection,
	const CVector3d& renderOrigin,
	CMaterial* pMaterial,
	bool isAddPass)
{
	const ScatterChunk_t* pChunk = CF_NULL;
	if (renderItem.m_pScatter)
	{
		pChunk = renderItem.m_pScatter->GetChunk(renderItem.m_ChunkIndex);
		if (!pChunk)
		{
			return;
		}
	}

	CMatrix4 model = CMatrix4(1.0f);
	if (renderItem.m_pRenderable)
	{
		model = renderItem.m_pRenderable->GetRelativeModelMatrix(
			renderOrigin);
	}
	else if (pChunk)
	{
		const CVector3d relative = pChunk->m_Anchor - renderOrigin;
		model.m_Data[12] = float32(relative.m_X);
		model.m_Data[13] = float32(relative.m_Y);
		model.m_Data[14] = float32(relative.m_Z);
	}
	else if (renderItem.m_pTransform)
	{
		model = renderItem.m_pTransform->GetRelativeWorldMatrix(
			renderOrigin);
	}

	CMaterial* pShaderMaterial = pMaterial;
	if (!pShaderMaterial && renderItem.m_pRenderable)
	{
		pShaderMaterial = renderItem.m_pRenderable->GetMaterial();
	}
	if (!pShaderMaterial || !pShaderMaterial->GetShader())
	{
		pShaderMaterial = GetDefaultMaterial(&renderer);
	}

	CMatrix4 mvp = viewProjection * model;

	CShader* pShader = pShaderMaterial->GetShader();
	const bool isSkybox = pShader &&
		pShader->GetType() == ShaderType_t::Skybox;
	if (pShader && renderItem.m_pMesh &&
		strstr(pShader->GetName(), "Normal") &&
		pShaderMaterial->GetTexture(
			MaterialTextureSlot_t::Normal).IsValid() &&
		!HasTangentAttribute(renderItem.m_pMesh->GetLayout()) &&
		!HasWarnedShader(pShader->GetName()))
	{
		Warning(
			"[DrawRenderItem] Shader %s needs tangents but the model has "
			"none, rebuild it with --tangents\n",
			pShader->GetName());
	}
	if (renderItem.m_pScatter)
	{
		const ShaderProgramHandle hInstancedHandle = pShader
			? (isAddPass
				? pShader->GetInstancedAddPassHandle()
				: pShader->GetInstancedHandle())
			: 0;
		if (!hInstancedHandle)
		{
			const char* pShaderName = pShader ? pShader->GetName() : "";
			if (!HasWarnedShader(pShaderName))
			{
				Warning(
					"[DrawRenderItem] Shader %s has no instanced variant, "
					"skipping scatter item\n",
					pShaderName);
			}

			return;
		}
	}
	if (!isSkybox && s_rFrustumCulling.GetBool())
	{
		Plane_t frustumPlanes[6];
		renderer.ExtractFrustumPlanes(mvp, frustumPlanes);
		CVector3 boundsCenter;
		CVector3 boundsExtent;
		if (renderItem.m_pRenderable)
		{
			renderItem.m_pRenderable->GetLocalBounds(
				boundsCenter,
				boundsExtent);
		}
		else if (pChunk)
		{
			boundsCenter = pChunk->m_Center;
			boundsExtent = pChunk->m_Extent;
		}
		else
		{
			boundsCenter = renderItem.m_pMesh->GetAABBCenter();
			boundsExtent = renderItem.m_pMesh->GetAABBExtent();
		}

		if (!renderer.TestAABBFrustum(
			boundsCenter,
			boundsExtent,
			frustumPlanes))
		{
			return;
		}
	}

	renderer.SetCullMode(pShaderMaterial->GetCullMode());

	if (pShader)
	{
		ShaderProgramHandle hProgram = pShader->GetHandle();
		if (renderItem.m_pScatter)
		{
			hProgram = isAddPass
				? pShader->GetInstancedAddPassHandle()
				: pShader->GetInstancedHandle();
		}
		else if (isAddPass)
		{
			hProgram = pShader->GetAddPassHandle();
		}

		renderer.SetShaderProgram(hProgram);

		constantBuffers.BindShared(renderer);

		const CUtlVector<CTexture*>& shaderTextures = pShader->GetTextures();
		for (int32 textureIndex = 0;
			textureIndex < shaderTextures.Count();
			textureIndex++)
		{
			CTexture* pShaderTexture = shaderTextures[textureIndex];
			if (pShaderTexture)
			{
				pShaderTexture->Bind(uint32(textureIndex));
			}
		}

		for (uint32 slot = 0; slot < s_MaterialMaxTextureSlots; slot++)
		{
			const CRef<CTexture>& texture = pShaderMaterial->GetTexture(slot);
			if (texture.IsValid())
			{
				texture->Bind(slot);
			}
		}

		constantBuffers.BindMaterialDefaults(renderer);
		pShaderMaterial->FlushProperties();
	}

	if (!isSkybox)
	{
		constantBuffers.SetModel(renderer, mvp, model);
	}

	if (renderItem.m_pScatter && pChunk)
	{
		if (renderItem.m_pMesh &&
			renderItem.m_SubMeshIndex >= 0 &&
			renderItem.m_pMesh->HasSubMeshes())
		{
			const CUtlVector<SubMesh_t>& subMeshes =
				renderItem.m_pMesh->GetSubMeshes();
			if (renderItem.m_SubMeshIndex < subMeshes.Count())
			{
				int32 subMeshIndex = renderItem.m_SubMeshIndex;
				CModel* pModel = renderItem.m_pMesh->GetData();
				if (pModel && pModel->GetLodCount() > 1)
				{
					int32 lodIndex = 0;
					const float32 tanHalfFOV =
						ScatterTanHalfFOVFromViewProjection(viewProjection);
					if (tanHalfFOV > 0.0f)
					{
						const CVector3d chunkWorldCenter =
							pChunk->m_Anchor + CVector3d(pChunk->m_Center);
						const CVector3d chunkOffset = chunkWorldCenter - renderOrigin;
						const float32 boundingRadius =
							renderItem.m_pMesh->GetAABBExtent().Length() *
							pChunk->m_MaxScale;
						const float32 screenSize = ScatterComputeScreenSize(
							boundingRadius,
							float32(chunkOffset.Length()),
							tanHalfFOV,
							CModel::GetLodBias());
						lodIndex = renderItem.m_pScatter->SelectChunkLod(
							renderItem.m_ChunkIndex,
							screenSize);
					}
					else
					{
						lodIndex = renderItem.m_pScatter->GetChunkLod(
							renderItem.m_ChunkIndex);
					}

					const ModelLod_t baseLod = pModel->GetLod(0);
					const int32 lodSubMeshOffset =
						renderItem.m_SubMeshIndex - int32(baseLod.m_FirstSubMesh);
					if (lodSubMeshOffset >= 0 &&
						lodSubMeshOffset < int32(baseLod.m_SubMeshCount))
					{
						const ModelLod_t selectedLod = pModel->GetLod(lodIndex);
						if (lodSubMeshOffset >= int32(selectedLod.m_SubMeshCount))
						{
							return;
						}

						subMeshIndex = int32(selectedLod.m_FirstSubMesh) +
							lodSubMeshOffset;
						if (subMeshIndex < 0 || subMeshIndex >= subMeshes.Count())
						{
							return;
						}
					}
				}

				const SubMesh_t& subMesh = subMeshes[subMeshIndex];
				const BufferHandle hInstanceBuffer =
					renderItem.m_pScatter->GetInstanceBuffer();
				if (subMesh.m_IndexCount > 0 &&
					renderItem.m_pMesh->GetIndexBuffer() &&
					hInstanceBuffer)
				{
					uint32 stride = renderItem.m_pMesh->GetLayout().GetStride();
					if (stride == 0)
					{
						stride = 3 * sizeof(float32);
					}

					renderer.SetVertexBuffer(
						renderItem.m_pMesh->GetVertexBuffer(),
						0,
						stride,
						0,
						&renderItem.m_pMesh->GetLayout());
					renderer.SetIndexBuffer(
						renderItem.m_pMesh->GetIndexBuffer(),
						0);
					renderer.DrawIndexedInstanced(
						subMesh.m_IndexCount,
						subMesh.m_IndexOffset,
						int32(subMesh.m_VertexOffset),
						subMesh.m_VertexCount,
						hInstanceBuffer,
						pChunk->m_First,
						pChunk->m_Count,
						GetScatterInstanceLayout());
				}
			}
		}
	}
	else if (renderItem.m_pRenderable)
	{
		renderItem.m_pRenderable->Draw(renderer);
	}
	else if (renderItem.m_SubMeshIndex >= 0 && renderItem.m_pMesh->HasSubMeshes())
	{
		const CUtlVector<SubMesh_t>& subMeshes =
			renderItem.m_pMesh->GetSubMeshes();
		if (renderItem.m_SubMeshIndex < subMeshes.Count())
		{
			const SubMesh_t& subMesh = subMeshes[renderItem.m_SubMeshIndex];

			uint32 stride = renderItem.m_pMesh->GetLayout().GetStride();
			if (stride == 0)
			{
				stride = 3 * sizeof(float32);
			}

			renderer.SetVertexBuffer(
				renderItem.m_pMesh->GetVertexBuffer(),
				0,
				stride,
				0,
				&renderItem.m_pMesh->GetLayout());

			if (subMesh.m_IndexCount > 0 &&
				renderItem.m_pMesh->GetIndexBuffer())
			{
				renderer.SetIndexBuffer(
					renderItem.m_pMesh->GetIndexBuffer(),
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
		renderItem.m_pMesh->Draw(renderer);
	}
}
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "RenderQueue.h"
#include "ecs/components/Light.h"
#include "ecs/components/Mesh.h"
#include "ecs/components/Scatter.h"
#include "ecs/components/Transform.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "renderer/texture/Texture.h"
#include "dbg.h"
#include "utils/UtlMemory.h"
#include "renderer/passes/MainLightShadowPass.h"
#include "renderer/passes/PointLightShadowPass.h"
#include "renderer/passes/ForwardBasePass.h"
#include "renderer/passes/ForwardAddPass.h"
#include "renderer/passes/WorldAnchoredPass.h"
#include "ecs/components/Camera.h"
#include "config/ConfigVar.h"
#include "debug/Profiler.h"
#include <string.h>

static CConfigVar s_rAntialiasing(
	"r_antialiasing",
	int32(-1),
	ConfigVarArchive,
	int32(-1),
	int32(AntialiasingMode_t::SubpixelMorphologicalAntialiasing),
	"Anti-aliasing mode: -1 default, 0 off, 1 FXAA, 2 SMAA");

static CConfigVar s_rFrustumCulling(
	"r_frustumculling",
	true,
	ConfigVarNone);

static CConfigVar s_rMSAA(
	"r_msaa",
	int32(-1),
	ConfigVarArchive,
	int32(-1),
	int32(8),
	"Multisample anti-aliasing: -1 default, 0 off, 2/4/8 samples");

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

static void DrawScatterCommand(
	const CDrawCommand& drawCommand,
	IRenderer& renderer,
	const ScatterChunk_t* pChunk)
{
	if (drawCommand.m_pMesh &&
		drawCommand.m_SubMeshIndex >= 0 &&
		drawCommand.m_pMesh->HasSubMeshes())
	{
		const CUtlVector<SubMesh_t>& subMeshes =
			drawCommand.m_pMesh->GetSubMeshes();
		if (drawCommand.m_SubMeshIndex < subMeshes.Count())
		{
			int32 subMeshIndex = drawCommand.m_SubMeshIndex;
			CModel* pModel = drawCommand.m_pMesh->GetData();
			if (pModel && pModel->GetLodCount() > 1)
			{
				const int32 lodIndex = drawCommand.m_pScatter->GetChunkLod(
					drawCommand.m_ChunkIndex);

				const ModelLod_t baseLod = pModel->GetLod(0);
				const int32 lodSubMeshOffset =
					drawCommand.m_SubMeshIndex - int32(baseLod.m_FirstSubMesh);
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
				drawCommand.m_pScatter->GetInstanceBuffer();
			if (subMesh.m_IndexCount > 0 &&
				drawCommand.m_pMesh->GetIndexBuffer() &&
				hInstanceBuffer)
			{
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
					GetScatterInstanceLayout());
			}
		}
	}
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

template<typename T>
static IRenderPass* CreatePass(const char* pName)
{
	void* pMemory = CUtlMemory::Alloc(sizeof(T));
	if (!pMemory)
	{
		Error("[CRenderQueueManager] Failed to allocate %s\n", pName);

		return CF_NULL;
	}

	return new(pMemory) T();
}

CRenderQueueManager::CRenderQueueManager() :
	m_RenderOrigin(0.0, 0.0, 0.0),
	m_pRenderer(CF_NULL)
{
	Set(this);
}

CRenderQueueManager::~CRenderQueueManager()
{
	Shutdown();
}

void CRenderQueueManager::Init(IRenderer& renderer)
{
	m_pRenderer = &renderer;
	m_EnvironmentLighting.Init(renderer);
	m_ShadowResources.Init(renderer);
	m_ConstantBuffers.Init(renderer);
	m_FXAAPass.Init(renderer);
	m_SMAAPass.Init(renderer);

	m_Passes.SetCount(RenderPassType_t::Count);

	m_Passes[RenderPassType_t::MainLightShadow] =
		CreatePass<CMainLightShadowPass>("main light shadow pass");
	m_Passes[RenderPassType_t::PointLightShadow] =
		CreatePass<CPointLightShadowPass>("point light shadow pass");
	m_Passes[RenderPassType_t::ForwardBase] =
		CreatePass<CForwardBasePass>("forward base pass");
	m_Passes[RenderPassType_t::ForwardAdd] =
		CreatePass<CForwardAddPass>("forward add pass");
	m_Passes[RenderPassType_t::WorldAnchored] =
		CreatePass<CWorldAnchoredPass>("world anchored pass");
}

void CRenderQueueManager::Shutdown()
{
	for (int32 i = 0; i < m_Passes.Count(); i++)
	{
		if (m_Passes[i])
		{
			m_Passes[i]->~IRenderPass();
			CUtlMemory::Free(m_Passes[i]);
		}
	}
	m_Passes.RemoveAll();

	m_SMAAPass.Shutdown();
	m_FXAAPass.Shutdown();
	m_ShadowResources.Shutdown();
	m_pGlobalEnvironmentMap.Reset();
	m_EnvironmentLighting.Shutdown();
	m_pRenderer = CF_NULL;
}

void CRenderQueueManager::Clear()
{
	m_Queues.RemoveAll();
}

void CRenderQueueManager::AddCommand(
	int32 queueID,
	const CDrawCommand& drawCommand)
{
	int32 queueIndex = -1;
	for (int32 i = 0; i < m_Queues.Count(); i++)
	{
		if (m_Queues[i].m_QueueID == queueID)
		{
			queueIndex = i;

			break;
		}
	}

	if (queueIndex == -1)
	{
		queueIndex = m_Queues.AddToTail(RenderQueueEntry_t(queueID));
	}
	m_Queues[queueIndex].m_Commands.AddToTail(drawCommand);
}

void CRenderQueueManager::SortQueues()
{
	for (int32 i = 0; i < m_Queues.Count(); i++)
	{
		CUtlVector<CDrawCommand>& commands = m_Queues[i].m_Commands;
		int32 count = commands.Count();
		if (count < 2)
		{
			continue;
		}

		bool isDescending = m_Queues[i].m_QueueID >= RenderQueue_t::Transparent;

		m_SortKeys.SetCount(count);
		for (int32 j = 0; j < count; j++)
		{
			m_SortKeys[j] = commands[j].m_SortKey;
		}

		m_SortOrder.SetCount(count);
		m_RadixSort.SortIndices(
			m_SortKeys.Base(),
			m_SortOrder.Base(),
			count,
			isDescending);

		m_SortedCommands.SetCount(count);
		for (int32 j = 0; j < count; j++)
		{
			m_SortedCommands[j] = commands[m_SortOrder[j]];
		}
		for (int32 j = 0; j < count; j++)
		{
			commands[j] = m_SortedCommands[j];
		}
	}
}

void CRenderQueueManager::SetRenderOrigin(const CVector3d& origin)
{
	m_RenderOrigin = origin;
}

void CRenderQueueManager::SetLightContext(const LightContext_t& lights)
{
	m_LightContext = lights;
}

void CRenderQueueManager::SetFog(const Fog_t& fog)
{
	m_Fog = fog;
}

void CRenderQueueManager::SetWind(const Wind_t& wind)
{
	m_Wind = wind;
}

void CRenderQueueManager::SetGlobalEnvironmentMap(CTexture* pTexture)
{
	if (pTexture != m_pGlobalEnvironmentMap.Get())
	{
		if (pTexture && m_pRenderer)
		{
			m_EnvironmentLighting.Build(*pTexture);
		}
		else
		{
			m_EnvironmentLighting.Reset();
		}
	}

	m_pGlobalEnvironmentMap.Reset(pTexture);
}

void CRenderQueueManager::SetDepthStencilForQueue(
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

void CRenderQueueManager::DrawCommand(
	const CDrawCommand& drawCommand,
	IRenderer& renderer,
	const CMatrix4& transform,
	const CVector3d& renderOrigin,
	CMaterial* pMaterial,
	bool isAddPass)
{
	const ScatterChunk_t* pChunk = nullptr;
	if (drawCommand.m_pScatter)
	{
		pChunk = drawCommand.m_pScatter->GetChunk(drawCommand.m_ChunkIndex);
		if (!pChunk)
		{
			return;
		}
	}

	CMatrix4 model = CMatrix4(1.0f);
	if (drawCommand.m_pRenderable)
	{
		model = drawCommand.m_pRenderable->GetRelativeModelMatrix(
			renderOrigin);
	}
	else if (pChunk)
	{
		const CVector3d relative = pChunk->m_Anchor - renderOrigin;
		model.m_Data[12] = float32(relative.m_X);
		model.m_Data[13] = float32(relative.m_Y);
		model.m_Data[14] = float32(relative.m_Z);
	}
	else if (drawCommand.m_pTransform)
	{
		model = drawCommand.m_pTransform->GetRelativeWorldMatrix(
			renderOrigin);
	}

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
			"[CRenderQueueManager::DrawCommand] Shader %s needs tangents but the model has "
			"none, rebuild it with --tangents\n",
			pShader->GetName());
	}
	if (drawCommand.m_pScatter)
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
					"[CRenderQueueManager::DrawCommand] Shader %s has no instanced variant, "
					"skipping scatter command\n",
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
		if (drawCommand.m_pRenderable)
		{
			drawCommand.m_pRenderable->GetLocalBounds(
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
			boundsCenter = drawCommand.m_pMesh->GetAABBCenter();
			boundsExtent = drawCommand.m_pMesh->GetAABBExtent();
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
		if (drawCommand.m_pScatter)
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

		m_ConstantBuffers.BindShared(renderer);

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

		m_ConstantBuffers.BindMaterialDefaults(renderer);
		pShaderMaterial->FlushProperties();
	}

	if (!isSkybox)
	{
		m_ConstantBuffers.SetModel(renderer, mvp, model);
	}

	if (drawCommand.m_pScatter && pChunk)
	{
		DrawScatterCommand(drawCommand, renderer, pChunk);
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

void CRenderQueueManager::Render(
	IRenderer& renderer,
	const CMatrix4& viewProjection,
	const CCamera* pCamera)
{
	CTexture::UpdateAnisoLevels();

	if (pCamera)
	{
		SetRenderOrigin(pCamera->GetWorldPosition());
	}

	m_ConstantBuffers.UpdateCamera(renderer, pCamera);

	RenderPassContext_t context;
	context.m_pRenderer = &renderer;
	context.m_pConstantBuffers = &m_ConstantBuffers;
	context.m_pCamera = pCamera;
	context.m_ViewProjection = viewProjection;
	context.m_LightSpaceMatrix = CMatrix4(1.0f);
	context.m_pLightContext = &m_LightContext;
	context.m_pQueues = &m_Queues;
	context.m_pShadowResources = &m_ShadowResources;
	context.m_pEnvironmentLighting = &m_EnvironmentLighting;

	context.m_pGlobalEnvironmentMap = m_pGlobalEnvironmentMap.Get();
	context.m_CurrentLightIndex = -1;

	int32 antialiasing = s_rAntialiasing.GetInt();
	if (antialiasing < 0 && pCamera)
	{
		antialiasing = pCamera->GetAntialiasing();
	}

	int32 msaaSampleCount = s_rMSAA.GetInt();
	if (msaaSampleCount < 0)
	{
		msaaSampleCount = pCamera ? pCamera->GetMSAASampleCount() : 0;
	}

	renderer.SetMSAASampleCount(
		msaaSampleCount > 0 ? uint32(msaaSampleCount) : 0);
	renderer.SetAlphaToCoverageEnabled(false);

	const int32 lightCount = m_LightContext.m_Count;
	int32 pointLightCount = 0;
	for (int32 i = 0; i < lightCount; i++)
	{
		if (m_LightContext.m_Lights[i].m_Type == LightType_t::Point)
		{
			pointLightCount++;
		}
	}

	const bool isSMAA = pCamera &&
		antialiasing == AntialiasingMode_t::SubpixelMorphologicalAntialiasing &&
		m_SMAAPass.Prepare();
	const bool isFXAA = pCamera && !isSMAA &&
		(antialiasing == AntialiasingMode_t::FastApproximateAntialiasing ||
			antialiasing ==
				AntialiasingMode_t::SubpixelMorphologicalAntialiasing) &&
		m_FXAAPass.IsReady();
	const bool isMSAA = renderer.GetMSAASampleCount() > 1;
	const bool isSRGBWrite = pointLightCount > 0 &&
		renderer.IsSRGBWriteSupported();
	const bool isIntermediate = pCamera &&
		(isSMAA || isFXAA || isMSAA || isSRGBWrite) &&
		renderer.BeginIntermediateTarget();

	if (pCamera)
	{
		renderer.SetRenderTarget(0);
		renderer.Clear(ClearAll, pCamera->GetBackgroundColor(), 1.0f, 0);
	}

	if (m_Passes.Count() >= RenderPassType_t::Count &&
		m_Passes[RenderPassType_t::MainLightShadow] &&
		m_Passes[RenderPassType_t::ForwardBase] &&
		m_Passes[RenderPassType_t::PointLightShadow] &&
		m_Passes[RenderPassType_t::ForwardAdd])
	{
		{
			PROFILE_SCOPE("Main Light Shadow");

			m_Passes[RenderPassType_t::MainLightShadow]->Render(
				context,
				this);
		}

		{
			PROFILE_SCOPE("Forward Base");

			m_Passes[RenderPassType_t::ForwardBase]->Render(
				context,
				this);
		}

		if (pointLightCount > 1)
			WarningOnce(
				"[CRenderQueueManager] %d point lights redraw shadows "
				"every frame\n",
				pointLightCount);

		for (int32 i = 0; i < lightCount; i++)
		{
			const Light_t& light = m_LightContext.m_Lights[i];
			if (light.m_Type == LightType_t::Point)
			{
				context.m_CurrentLightIndex = i;

				{
					PROFILE_SCOPE("Point Light Shadow");

					m_Passes[RenderPassType_t::PointLightShadow]->Render(
						context,
						this);
				}

				{
					PROFILE_SCOPE("Forward Add");

					m_Passes[RenderPassType_t::ForwardAdd]->Render(
						context,
						this);
				}
			}
		}
	}

	renderer.SetCullMode(CullMode_t::Back);
	renderer.SetRenderTarget(0);
	if (m_Passes.Count() > RenderPassType_t::WorldAnchored &&
		m_Passes[RenderPassType_t::WorldAnchored])
	{
		m_Passes[RenderPassType_t::WorldAnchored]->Render(context, this);
	}

	if (isIntermediate)
	{
		renderer.EndIntermediateTarget();
		if (isSMAA)
		{
			PROFILE_SCOPE("SMAA");

			m_SMAAPass.Render(renderer.GetIntermediateColorTexture());
		}
		else if (isFXAA)
		{
			PROFILE_SCOPE("FXAA");

			m_FXAAPass.Render(renderer.GetIntermediateColorTexture());
		}
		else
		{
			renderer.BlitIntermediateTarget();
		}
	}
}

void CRenderQueueManager::UpdateGlobalBuffers(
	const CMatrix4& lightSpaceMatrix,
	const ShadowCascade_t& cascades,
	const LightContext_t& lights,
	const Light_t* pDirLight,
	bool isAddPass,
	int32 currentLightIndex,
	const CCamera* pCamera)
{
	float32 shadowMapResolution = float32(m_ShadowResources.GetMainSize());

	const float32 cameraY = pCamera
		? float32(pCamera->GetWorldPosition().m_Y)
		: 0.0f;
	m_ConstantBuffers.UpdateScene(
		*m_pRenderer,
		lightSpaceMatrix,
		pDirLight,
		shadowMapResolution,
		cascades,
		m_Fog,
		m_Wind,
		cameraY);
	m_ConstantBuffers.UpdateLighting(
		*m_pRenderer,
		lights,
		m_EnvironmentLighting,
		isAddPass,
		currentLightIndex);
}
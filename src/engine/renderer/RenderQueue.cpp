//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "RenderQueue.h"
#include "ecs/components/Light.h"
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

static CConfigVar s_rMSAA(
	"r_msaa",
	int32(-1),
	ConfigVarArchive,
	int32(-1),
	int32(8),
	"Multisample anti-aliasing: -1 default, 0 off, 2/4/8 samples");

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
	m_DrawContext.Init(renderer);
	m_AmbientOcclusionPass.Init(renderer);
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
	m_AmbientOcclusionPass.Shutdown();
	m_ShadowResources.Shutdown();
	m_pGlobalEnvironmentMap.Reset();
	m_EnvironmentLighting.Shutdown();
	m_pRenderer = CF_NULL;
}

void CRenderQueueManager::Clear()
{
	for (int32 i = 0; i < m_Queues.Count(); i++)
	{
		m_Queues[i].m_Commands.RemoveAll();
	}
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
		int32 insertIndex = 0;
		while (insertIndex < m_Queues.Count() &&
			m_Queues[insertIndex].m_QueueID < queueID)
		{
			insertIndex++;
		}

		queueIndex = m_Queues.InsertBefore(
			insertIndex,
			RenderQueueEntry_t(queueID));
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

void CRenderQueueManager::SetAmbientOcclusion(
	const AmbientOcclusion_t& ambientOcclusion)
{
	m_AmbientOcclusion = ambientOcclusion;
}

void CRenderQueueManager::SetColorAdjustments(
	const ColorAdjustments_t& colorAdjustments)
{
	m_ColorAdjustments = colorAdjustments;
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

	m_DrawContext.UpdateCamera(renderer, pCamera);

	RenderPassContext_t context;
	context.m_pRenderer = &renderer;
	context.m_pDrawContext = &m_DrawContext;
	context.m_RenderOrigin = m_RenderOrigin;
	context.m_pFog = &m_Fog;
	context.m_pWind = &m_Wind;
	context.m_pAmbientOcclusion = &m_AmbientOcclusion;
	context.m_pColorAdjustments = &m_ColorAdjustments;
	context.m_pCamera = pCamera;
	context.m_ViewProjection = viewProjection;
	context.m_LightSpaceMatrix = CMatrix4(1.0f);
	context.m_pLightContext = &m_LightContext;
	context.m_pQueues = &m_Queues;
	context.m_pShadowResources = &m_ShadowResources;
	context.m_pEnvironmentLighting = &m_EnvironmentLighting;
	context.m_pAmbientOcclusionPass = &m_AmbientOcclusionPass;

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

			m_Passes[RenderPassType_t::MainLightShadow]->Render(context);
		}

		{
			PROFILE_SCOPE("Ambient Occlusion");

			m_AmbientOcclusionPass.Render(context);
		}

		{
			PROFILE_SCOPE("Forward Base");

			m_Passes[RenderPassType_t::ForwardBase]->Render(context);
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

					m_Passes[RenderPassType_t::PointLightShadow]->
						Render(context);
				}

				{
					PROFILE_SCOPE("Forward Add");

					m_Passes[RenderPassType_t::ForwardAdd]->Render(context);
				}
			}
		}
	}

	renderer.SetCullMode(CullMode_t::Back);
	renderer.SetRenderTarget(0);
	if (m_Passes.Count() > RenderPassType_t::WorldAnchored &&
		m_Passes[RenderPassType_t::WorldAnchored])
	{
		m_Passes[RenderPassType_t::WorldAnchored]->Render(context);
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
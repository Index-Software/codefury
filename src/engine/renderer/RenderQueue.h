//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef RENDERQUEUE_H
#define RENDERQUEUE_H

#pragma once

#include "renderer/Renderer.h"
#include "renderer/DrawCommand.h"
#include "renderer/RenderTypes.h"
#include "renderer/passes/RenderPass.h"
#include "renderer/DrawContext.h"
#include "WrenBind.h"
#include "utils/UtlVector.h"
#include "utils/RadixSort.h"
#include "utils/RefCounted.h"
#include "Matrix4.h"
#include "Vector4.h"
#include "renderer/ibl/EnvironmentLighting.h"
#include "renderer/ShadowResources.h"
#include "renderer/ShadowCascade.h"
#include "renderer/passes/AmbientOcclusionPass.h"
#include "renderer/passes/FXAAPass.h"
#include "renderer/passes/SMAAPass.h"

class CTexture;
class CCamera;

struct RenderQueueEntry_t
{
	CUtlVector<CDrawCommand> m_Commands;
	int32 m_QueueID;

	RenderQueueEntry_t() :
		m_QueueID(0)
	{
	}

	RenderQueueEntry_t(int32 queueID) :
		m_QueueID(queueID)
	{
	}
};

class CRenderQueueManager : public CWrenBindSingleton<CRenderQueueManager>
{
	WREN_SINGLETON_DECL()
public:
	CRenderQueueManager();
	~CRenderQueueManager();

	void Init(IRenderer& renderer);
	void Shutdown();

	void Clear() WREN_BIND_SINGLETON("clear()", s_pRenderQueue);
	void AddCommand(int32 queueID, const CDrawCommand& drawCommand);
	void SortQueues();

	void SetRenderOrigin(const CVector3d& origin);
	const CVector3d& GetRenderOrigin() const
	{
		return m_RenderOrigin;
	}
	void SetLightContext(const LightContext_t& lights);
	void SetFog(const Fog_t& fog);
	void SetWind(const Wind_t& wind);
	void SetAmbientOcclusion(const AmbientOcclusion_t& ambientOcclusion);
	void SetColorAdjustments(const ColorAdjustments_t& colorAdjustments);
	void SetGlobalEnvironmentMap(CTexture* pTexture) WREN_BIND_SINGLETON(
		"setGlobalEnvironmentMap(_)",
		s_pRenderQueue);

	void Render(
		IRenderer& renderer,
		const CMatrix4& viewProjection,
		const CCamera* pCamera = CF_NULL);
private:
	CVector3d m_RenderOrigin;
	LightContext_t m_LightContext;
	Fog_t m_Fog;
	Wind_t m_Wind;
	AmbientOcclusion_t m_AmbientOcclusion;
	ColorAdjustments_t m_ColorAdjustments;
	CEnvironmentLighting m_EnvironmentLighting;
	CRadixSort m_RadixSort;
	CShadowResources m_ShadowResources;
	CDrawContext m_DrawContext;
	CAmbientOcclusionPass m_AmbientOcclusionPass;
	CFXAAPass m_FXAAPass;
	CSMAAPass m_SMAAPass;

	CUtlVector<RenderQueueEntry_t> m_Queues;
	CUtlVector<IRenderPass*> m_Passes;
	CUtlVector<float32> m_SortKeys;
	CUtlVector<int32> m_SortOrder;
	CUtlVector<CDrawCommand> m_SortedCommands;

	CRef<CTexture> m_pGlobalEnvironmentMap;
	IRenderer* m_pRenderer;
};

#endif // RENDERQUEUE_H
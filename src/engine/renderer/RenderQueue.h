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
#include "WrenBind.h"
#include "utils/UtlVector.h"
#include "utils/RadixSort.h"
#include "utils/RefCounted.h"
#include "Matrix4.h"
#include "Vector4.h"
#include "renderer/ibl/EnvironmentLighting.h"
#include "renderer/ConstantBuffers.h"
#include "renderer/ShadowResources.h"
#include "renderer/ShadowCascade.h"
#include "renderer/passes/FXAAPass.h"
#include "renderer/passes/SMAAPass.h"

class CMaterial;
class CTexture;
class CCamera;
class CRenderQueueManager;

struct RenderQueue_t
{
	enum Enum
	{
		Background = 4,
		Opaque = 8,
		Cutoff = 16,
		Transparent = 20,
		Overlay = 24
	};
};

static inline bool IsShadowCasterQueue(int32 queueID)
{
	return queueID != RenderQueue_t::Background &&
		queueID < RenderQueue_t::Transparent;
}

struct ShadowCascade_t
{
	CVector4 m_Scale[4];
	CVector4 m_Offset[4];
	CVector4 m_Params;

	ShadowCascade_t() :
		m_Params(1.0f, 1.0f, 0.0f, 0.0f)
	{
		for (int32 i = 0; i < 4; i++)
		{
			m_Scale[i] = CVector4(1.0f, 1.0f, 1.0f, 1.0f);
			m_Offset[i] = CVector4(0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
};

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

struct RenderPassType_t
{
	enum Enum
	{
		MainLightShadow = 0,
		PointLightShadow,
		ForwardBase,
		ForwardAdd,
		WorldAnchored,
		Count
	};
};

struct RenderPassContext_t
{
	CMatrix4 m_ViewProjection;
	CMatrix4 m_LightSpaceMatrix;
	ShadowCascade_t m_Cascades;
	IRenderer* m_pRenderer;
	CConstantBuffers* m_pConstantBuffers;
	const CCamera* m_pCamera;
	const LightContext_t* m_pLightContext;
	CUtlVector<RenderQueueEntry_t>* m_pQueues;
	const CShadowResources* m_pShadowResources;
	const CEnvironmentLighting* m_pEnvironmentLighting;
	CTexture* m_pGlobalEnvironmentMap;
	int32 m_CurrentLightIndex;
};

class IRenderPass
{
public:
	virtual ~IRenderPass()
	{
	}

	virtual void Render(
		RenderPassContext_t& context,
		CRenderQueueManager* pManager) = 0;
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
	void SetGlobalEnvironmentMap(CTexture* pTexture) WREN_BIND_SINGLETON(
		"setGlobalEnvironmentMap(_)",
		s_pRenderQueue);
	void SetDepthStencilForQueue(
		IRenderer& renderer,
		int32 queueID,
		bool overrideDepthWrite = false) const;

	void DrawCommand(
		const CDrawCommand& drawCommand,
		IRenderer& renderer,
		const CMatrix4& transform,
		const CVector3d& renderOrigin,
		CMaterial* pMaterial = nullptr,
		bool isAddPass = false);

	void Render(
		IRenderer& renderer,
		const CMatrix4& viewProjection,
		const CCamera* pCamera = CF_NULL);

	void UpdateGlobalBuffers(
		const CMatrix4& lightSpaceMatrix,
		const ShadowCascade_t& cascades,
		const LightContext_t& lights,
		const Light_t* pDirLight,
		bool isAddPass = false,
		int32 currentLightIndex = -1,
		const CCamera* pCamera = CF_NULL);
private:
	CVector3d m_RenderOrigin;
	LightContext_t m_LightContext;
	Fog_t m_Fog;
	Wind_t m_Wind;
	CEnvironmentLighting m_EnvironmentLighting;
	CRadixSort m_RadixSort;
	CShadowResources m_ShadowResources;
	CConstantBuffers m_ConstantBuffers;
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
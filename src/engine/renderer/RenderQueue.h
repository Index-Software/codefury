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
#include "renderer/RenderItem.h"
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

struct Light_t
{
	CColor m_Color;
	CVector3 m_Position;
	CVector3d m_WorldPosition;
	CVector3 m_Direction;
	float32 m_Intensity;
	float32 m_Radius;
	float32 m_ShadowCenterOffset;
	float32 m_ShadowDistance;
	float32 m_ShadowOrthoSize;
	float32 m_ShadowNearPlane;
	float32 m_ShadowFarPlane;
	float32 m_ShadowResolution;
	float32 m_ShadowStrength;
	float32 m_ShadowBias;
	int32 m_ShadowCascadeCount;
	ShadowCascadeSplits_t m_ShadowCascadeSplits;
	int32 m_Type;

	Light_t() :
		m_Color(1.0f, 1.0f, 1.0f),
		m_Position(0.0f, 0.0f, 0.0f),
		m_WorldPosition(0.0, 0.0, 0.0),
		m_Direction(0.0f, -1.0f, 0.0f),
		m_Intensity(1.0f),
		m_Radius(10.0f),
		m_ShadowCenterOffset(30.0f),
		m_ShadowDistance(50.0f),
		m_ShadowOrthoSize(0.0f),
		m_ShadowNearPlane(-100.0f),
		m_ShadowFarPlane(300.0f),
		m_ShadowResolution(4096.0f),
		m_ShadowStrength(1.0f),
		m_ShadowBias(0.001f),
		m_ShadowCascadeCount(0),
		m_Type(0)
	{
	}
};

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

struct Fog_t
{
	CColor m_Color;
	float32 m_Density;
	float32 m_HeightFalloff;
	float32 m_Height;
	float32 m_StartDistance;
	float32 m_MaxOpacity;

	Fog_t() :
		m_Color(0.6f, 0.7f, 0.8f),
		m_Density(0.0f),
		m_HeightFalloff(0.0f),
		m_Height(0.0f),
		m_StartDistance(0.0f),
		m_MaxOpacity(1.0f)
	{
	}
};

struct Wind_t
{
	float32 m_DirectionX;
	float32 m_DirectionZ;
	float32 m_Strength;
	float32 m_Speed;

	Wind_t() :
		m_DirectionX(1.0f),
		m_DirectionZ(0.0f),
		m_Strength(0.0f),
		m_Speed(1.0f)
	{
	}
};

struct LightContext_t
{
	Light_t m_Lights[CF_MAX_LIGHTS];
	int32 m_Count;

	LightContext_t() :
		m_Count(0)
	{
	}
};

struct RenderQueueEntry_t
{
	CUtlVector<RenderItem_t> m_Items;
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
	void AddItem(int32 queueID, const RenderItem_t& renderItem);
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
	void Render(
		IRenderer& renderer,
		const CMatrix4& viewProjection,
		const CCamera* pCamera = CF_NULL)
		WREN_BIND_FWD("render(_)", "WrenFwd_CRenderQueueManager_Render");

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
	CUtlVector<RenderItem_t> m_SortedItems;

	CRef<CTexture> m_pGlobalEnvironmentMap;
	IRenderer* m_pRenderer;
	bool m_HasWarnedPointShadows;
};

#endif // RENDERQUEUE_H
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef RENDERPASS_H
#define RENDERPASS_H

#pragma once

#include "renderer/RenderTypes.h"
#include "renderer/ShadowCascade.h"
#include "Matrix4.h"
#include "utils/UtlVector.h"

class IRenderer;
class CCamera;
class CDrawContext;
class CShadowResources;
class CEnvironmentLighting;
class CAmbientOcclusionPass;
class CTexture;
struct RenderQueueEntry_t;

struct RenderPassContext_t
{
	ShadowCascade_t m_Cascades;
	CMatrix4 m_ViewProjection;
	CMatrix4 m_LightSpaceMatrix;
	CVector3d m_RenderOrigin;
	IRenderer* m_pRenderer;
	CDrawContext* m_pDrawContext;
	const CCamera* m_pCamera;
	const LightContext_t* m_pLightContext;
	const Fog_t* m_pFog;
	const Wind_t* m_pWind;
	const AmbientOcclusion_t* m_pAmbientOcclusion;
	const ColorAdjustments_t* m_pColorAdjustments;
	CUtlVector<RenderQueueEntry_t>* m_pQueues;
	const CShadowResources* m_pShadowResources;
	const CEnvironmentLighting* m_pEnvironmentLighting;
	const CAmbientOcclusionPass* m_pAmbientOcclusionPass;
	CTexture* m_pGlobalEnvironmentMap;
	int32 m_CurrentLightIndex;
};

class IRenderPass
{
public:
	virtual ~IRenderPass()
	{
	}

	virtual void Render(RenderPassContext_t& context) = 0;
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

#endif // RENDERPASS_H
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef POINTLIGHTSHADOWPASS_H
#define POINTLIGHTSHADOWPASS_H

#pragma once

#include "renderer/RenderQueue.h"
#include "Vector3.h"
#include "Vector3d.h"

class CPointLightShadowPass : public IRenderPass
{
public:
	CPointLightShadowPass();

	virtual void Render(
		RenderPassContext_t& context,
		CRenderQueueManager* pManager) CF_OVERRIDE;

private:
	struct ShadowCaster_t
	{
		CMatrix4 m_Model;
		CMesh* m_pMesh;
		const IRenderable* m_pRenderable;
		CMaterial* m_pMaterial;
		CTexture* m_pTexture;
		float32 m_Cutoff;
		float32 m_CutoffFade;
		CullMode_t::Enum m_CullMode;
		int32 m_SubMeshIndex;

		ShadowCaster_t() :
			m_Model(1.0f),
			m_pMesh(CF_NULL),
			m_pRenderable(CF_NULL),
			m_pMaterial(CF_NULL),
			m_pTexture(CF_NULL),
			m_Cutoff(0.5f),
			m_CutoffFade(0.0f),
			m_CullMode(CullMode_t::Back),
			m_SubMeshIndex(-1)
		{
		}
	};

	bool UpdateCache(
		const RenderPassContext_t& context,
		const CVector3d& lightPos,
		const CVector3d& fadeOffset);

	CUtlVector<ShadowCaster_t> m_Casters;
	CVector3d m_LightPos;
	CVector3d m_CutoffFadeOffset;
	bool m_HasCutoffFadeCasters;
	RenderTargetHandle m_hRenderTarget;
	int32 m_RedrawFrames;
	bool m_IsCached;
};

#endif // POINTLIGHTSHADOWPASS_H
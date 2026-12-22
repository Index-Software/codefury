//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SHADOWCACHE_H
#define SHADOWCACHE_H

#pragma once

#include "renderer/passes/RenderPass.h"
#include "Vector3.h"
#include "Vector3d.h"

class CMaterial;
class CMesh;
class CTexture;
class IRenderable;

class CShadowCache
{
public:
	CShadowCache();

	bool Update(
		const RenderPassContext_t& context,
		const CVector3d& lightPos,
		const CVector3d& fadeOffset);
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
			m_pMesh(nullptr),
			m_pRenderable(nullptr),
			m_pMaterial(nullptr),
			m_pTexture(nullptr),
			m_Cutoff(0.5f),
			m_CutoffFade(0.0f),
			m_CullMode(CullMode_t::Back),
			m_SubMeshIndex(-1)
		{
		}
	};

	CUtlVector<ShadowCaster_t> m_Casters;
	CVector3d m_LightPos;
	CVector3d m_CutoffFadeOffset;
	bool m_HasCutoffFadeCasters;
	RenderTargetHandle m_hRenderTarget;
	bool m_IsCached;
};

#endif // SHADOWCACHE_H
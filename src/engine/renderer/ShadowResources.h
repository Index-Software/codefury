//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SHADOWRESOURCES_H
#define SHADOWRESOURCES_H

#pragma once

#include "renderer/Renderer.h"
#include "renderer/ShadowCascade.h"
#include "utils/RefCounted.h"

class CMaterial;
class CVector4;

class CShadowResources
{
public:
	CShadowResources();
	~CShadowResources();

	bool Init(IRenderer& renderer);
	void Shutdown();

	static bool IsShadowCasterQueue(int32 queueID);
	static bool IsEnabled();
	static int32 GetCascadeCount();
	static float32 GetCascadeSplit();
	static float32 GetCascadeBlend();
	static int32 GetMaxCascadeCount();
	static int32 ResolveCascadeCount(
		int32 perLightCount,
		int32 globalCount,
		int32 maxCount);
	static int32 GetEffectiveCascadeCount(int32 perLightCount);
	static bool TryResolveCascadeSplits(
		const ShadowCascadeSplits_t& fractions,
		int32 cascadeCount,
		float32 nearDepth,
		float32 totalFar,
		float32 splitLambda,
		float32 outSplits[5]);

	bool HasMainShadow() const
	{
		return m_hMainRenderTarget != 0 && m_pCastMaterial.IsValid();
	}

	bool HasPointShadow() const
	{
		return m_hPointRenderTarget != 0 && m_pCastMaterial.IsValid();
	}

	RenderTargetHandle GetMainRenderTarget() const
	{
		return m_hMainRenderTarget;
	}

	TextureHandle GetMainTexture() const
	{
		return m_hMainTexture;
	}

	RenderTargetHandle GetPointRenderTarget() const
	{
		return m_hPointRenderTarget;
	}

	TextureHandle GetPointTexture() const
	{
		return m_hPointTexture;
	}

	CMaterial* GetCastMaterial() const
	{
		return m_pCastMaterial.Get();
	}

	CMaterial* GetCastMaterialFor(
		CMaterial* pMaterial,
		const CVector4& cutoffFadeOffset,
		bool useWind = true) const;

	uint32 GetMainSize() const
	{
		return m_MainSize;
	}

	uint32 GetCascadeTileSize(int32 cascadeCount) const
	{
		return cascadeCount > 1 ? m_MainSize / 2 : m_MainSize;
	}
private:
	CShadowResources(const CShadowResources&);
	CShadowResources& operator=(const CShadowResources&);

	CRef<CMaterial> m_pCastMaterial;
	CRef<CMaterial> m_pCutoutCastMaterial;
	CRef<CMaterial> m_pTerrainCastMaterial;
	IRenderer* m_pRenderer;
	RenderTargetHandle m_hMainRenderTarget;
	RenderTargetHandle m_hPointRenderTarget;
	TextureHandle m_hMainTexture;
	TextureHandle m_hPointTexture;
	uint32 m_MainSize;
};

#endif // SHADOWRESOURCES_H
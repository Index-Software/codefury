//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ShadowResources.h"
#include "renderer/RenderTypes.h"
#include "renderer/ShadowLayout.h"
#include "renderer/shader/Shader.h"
#include "renderer/material/Material.h"
#include "config/ConfigVar.h"
#include "dbg.h"
#include <math.h>
#include <string.h>

static CConfigVar s_rShadows("r_shadows", true, ConfigVarArchive);

static CConfigVar s_rShadowMapSize(
	"r_shadowmapsize",
	float32(s_MainShadowMapSize),
	ConfigVarArchive | ConfigVarNeedsApply,
	256.0f,
	float32(s_MainShadowMapSize));

#ifdef PLATFORM_PS3
static const int32 s_MaxShadowCascadeCount = 2;
#else // !PLATFORM_PS3
static const int32 s_MaxShadowCascadeCount = 4;
#endif // !PLATFORM_PS3

static CConfigVar s_rShadowCascades(
	"r_shadowcascades",
	s_DefaultShadowCascadeCount,
	ConfigVarArchive,
	int32(1),
	int32(s_MaxShadowCascadeCount),
	"Directional shadow cascades");

static CConfigVar s_rShadowCascadeSplit(
	"r_shadowcascadesplit",
	0.75f,
	ConfigVarArchive,
	0.0f,
	1.0f,
	"Directional shadow cascade split: 0 log, 1 uniform");

static CConfigVar s_rShadowCascadeBlend(
	"r_shadowcascadeblend",
	0.1f,
	ConfigVarArchive,
	0.0f,
	0.5f,
	"Directional shadow cascade blend band");

static void WarnCascadeConfigOnce(
	const char* pName,
	float32 value,
	float32 clamped)
{
	static bool s_Warned = false;
	if (s_Warned)
	{
		return;
	}

	s_Warned = true;
	Warning(
		"[CShadowResources] %s value %g is out of range; "
		"clamping to %g\n",
		pName,
		value,
		clamped);
}

static void WarnCascadeSplitsOnce(const char* pReason)
{
	static bool s_Warned = false;
	if (s_Warned)
	{
		return;
	}

	s_Warned = true;
	Warning(
		"[CShadowResources] %s; using automatic cascade splits\n",
		pReason);
}

static TextureHandle SetupCompareTexture(
	IRenderer& renderer,
	RenderTargetHandle hRenderTarget)
{
	if (!hRenderTarget)
	{
		return 0;
	}

	const TextureHandle hTexture =
		renderer.GetRenderTargetDepthTexture(hRenderTarget);
	if (hTexture)
	{
		renderer.SetTextureCompareMode(
			hTexture,
			TextureCompareMode_t::RefToTexture);
	}

	return hTexture;
}

CShadowResources::CShadowResources() :
	m_pRenderer(nullptr),
	m_hMainRenderTarget(0),
	m_hPointRenderTarget(0),
	m_hMainTexture(0),
	m_hPointTexture(0),
	m_MainSize(0)
{
}

CShadowResources::~CShadowResources()
{
	Shutdown();
}

bool CShadowResources::Init(IRenderer& renderer)
{
	Shutdown();

	m_pRenderer = &renderer;
	m_MainSize = uint32(s_rShadowMapSize.GetFloat());

	m_hMainRenderTarget = renderer.CreateRenderTarget(
		m_MainSize,
		m_MainSize,
		TextureFormat_t::RGBA8,
		TextureFormat_t::Depth24Stencil8);

#ifdef CF_POINT_SHADOW_ATLAS
	m_hPointRenderTarget = renderer.CreateRenderTarget(
		s_PointShadowAtlasWidth,
		s_PointShadowAtlasHeight,
		TextureFormat_t::RGBA8,
		TextureFormat_t::Depth24Stencil8);
#else // !CF_POINT_SHADOW_ATLAS
	m_hPointRenderTarget = renderer.CreateRenderTargetCube(
		s_PointShadowCubeSize,
		TextureFormat_t::RGBA8,
		TextureFormat_t::Depth24Stencil8);
#endif // !CF_POINT_SHADOW_ATLAS

	m_hMainTexture = SetupCompareTexture(renderer, m_hMainRenderTarget);
	m_hPointTexture = SetupCompareTexture(renderer, m_hPointRenderTarget);

	CRef<CShader> pDepthShader = CRef<CShader>::Create(&renderer);
	if (pDepthShader.IsValid() &&
		pDepthShader->CreateFromSource("lighting/ShadowCast"))
	{
		m_pCastMaterial = CRef<CMaterial>::Create(&renderer);
		m_pCastMaterial->SetShader(pDepthShader.Get());
	}

	CRef<CShader> pCutoutDepthShader = CRef<CShader>::Create(&renderer);
	if (pCutoutDepthShader.IsValid() &&
		pCutoutDepthShader->CreateFromSource("lighting/ShadowCastCutout"))
	{
		m_pCutoutCastMaterial = CRef<CMaterial>::Create(&renderer);
		m_pCutoutCastMaterial->SetShader(pCutoutDepthShader.Get());
		m_pCutoutCastMaterial->SetFloat("Cutoff", 0.5f);
		m_pCutoutCastMaterial->SetFloat("CutoffFade", 0.0f);
		m_pCutoutCastMaterial->SetVector(
			"CutoffFadeOffset",
			CVector4(0.0f, 0.0f, 0.0f, 0.0f));
	}
	else
	{
		Warning(
			"[CShadowResources] Failed to create cutout shadow caster\n");
	}

	CRef<CShader> pTerrainDepthShader = CRef<CShader>::Create(&renderer);
	if (pTerrainDepthShader.IsValid() &&
		pTerrainDepthShader->CreateFromSource("lighting/TerrainShadowCast"))
	{
		m_pTerrainCastMaterial = CRef<CMaterial>::Create(&renderer);
		m_pTerrainCastMaterial->SetShader(pTerrainDepthShader.Get());
	}
	else
	{
		Warning(
			"[CShadowResources] Failed to create terrain shadow caster\n");
	}

	if (!HasMainShadow() || !HasPointShadow())
	{
		Error("[CShadowResources] Failed to create shadow resources\n");

		return false;
	}

	return true;
}

void CShadowResources::Shutdown()
{
	if (m_pRenderer)
	{
		if (m_hMainRenderTarget)
		{
			m_pRenderer->DestroyRenderTarget(m_hMainRenderTarget);
		}

		if (m_hPointRenderTarget)
		{
			m_pRenderer->DestroyRenderTarget(m_hPointRenderTarget);
		}

		m_pRenderer = nullptr;
	}

	m_hMainRenderTarget = 0;
	m_hPointRenderTarget = 0;
	m_hMainTexture = 0;
	m_hPointTexture = 0;
	m_pCastMaterial.Reset();
	m_pCutoutCastMaterial.Reset();
	m_pTerrainCastMaterial.Reset();
}

bool CShadowResources::IsShadowCasterQueue(int32 queueID)
{
	return queueID != RenderQueue_t::Background &&
		queueID < RenderQueue_t::Transparent;
}

bool CShadowResources::IsEnabled()
{
	return s_rShadows.GetBool();
}

int32 CShadowResources::GetCascadeCount()
{
	const int32 count = s_rShadowCascades.GetInt();

	if (count < 1)
	{
		return 1;
	}

	if (count > s_MaxShadowCascadeCount)
	{
		return s_MaxShadowCascadeCount;
	}

	return count;
}

float32 CShadowResources::GetCascadeSplit()
{
	float32 split = s_rShadowCascadeSplit.GetFloat();
	if (!(split >= 0.0f))
	{
		WarnCascadeConfigOnce("r_shadowcascadesplit", split, 0.0f);
		split = 0.0f;
	}
	else if (split > 1.0f)
	{
		WarnCascadeConfigOnce("r_shadowcascadesplit", split, 1.0f);
		split = 1.0f;
	}

	return split;
}

float32 CShadowResources::GetCascadeBlend()
{
	float32 blend = s_rShadowCascadeBlend.GetFloat();
	if (!(blend >= 0.0f))
	{
		WarnCascadeConfigOnce("r_shadowcascadeblend", blend, 0.0f);
		blend = 0.0f;
	}
	else if (blend > 0.5f)
	{
		WarnCascadeConfigOnce("r_shadowcascadeblend", blend, 0.5f);
		blend = 0.5f;
	}

	return blend;
}

int32 CShadowResources::GetMaxCascadeCount()
{
	return s_MaxShadowCascadeCount;
}

int32 CShadowResources::ResolveCascadeCount(
	int32 perLightCount,
	int32 globalCount,
	int32 maxCount)
{
	if (maxCount < 1)
	{
		return 1;
	}

	const int32 count = perLightCount > 0 ? perLightCount : globalCount;
	if (count < 1)
	{
		return 1;
	}

	if (count > maxCount)
	{
		static bool s_Warned = false;
		if (!s_Warned)
		{
			s_Warned = true;
			Warning(
				"[CShadowResources] Shadow cascade count %d exceeds "
				"the platform maximum %d; using %d\n",
				count,
				maxCount,
				maxCount);
		}

		return maxCount;
	}

	return count;
}

int32 CShadowResources::GetEffectiveCascadeCount(int32 perLightCount)
{
	return ResolveCascadeCount(
		perLightCount,
		GetCascadeCount(),
		GetMaxCascadeCount());
}

bool CShadowResources::TryResolveCascadeSplits(
	const ShadowCascadeSplits_t& fractions,
	int32 cascadeCount,
	float32 nearDepth,
	float32 totalFar,
	float32 splitLambda,
	float32 outSplits[5])
{
	if (cascadeCount < 2 ||
		cascadeCount > ShadowCascadeSplits_t::MaxCascadeCount ||
		!(totalFar > nearDepth))
	{
		return false;
	}

	float32 lambda = splitLambda;
	if (!(lambda >= 0.0f))
	{
		lambda = 0.0f;
	}
	else if (lambda > 1.0f)
	{
		lambda = 1.0f;
	}

	float32 previousFraction = 0.0f;
	for (int32 i = 0; i < fractions.Count(); i++)
	{
		const float32 fraction = fractions[i];
		if (!(fraction > previousFraction) || !(fraction < 1.0f))
		{
			WarnCascadeSplitsOnce("Invalid shadow cascade splits");
			return false;
		}

		previousFraction = fraction;
	}

	if (fractions.Count() < cascadeCount - 1)
	{
		if (!fractions.IsEmpty())
		{
			WarnCascadeSplitsOnce(
				"Not enough shadow cascade splits for the cascade count");
		}

		return false;
	}

	outSplits[0] = nearDepth;
	outSplits[cascadeCount] = totalFar;
	for (int32 i = 1; i < cascadeCount; i++)
	{
		const float32 fraction = fractions[i - 1];
		const float32 uniformSplit =
			nearDepth + (totalFar - nearDepth) * fraction;
		float32 logSplit = uniformSplit;
		if (nearDepth > 0.0f && totalFar > 0.0f)
		{
			logSplit = nearDepth * powf(totalFar / nearDepth, fraction);
		}

		float32 split = lambda * logSplit + (1.0f - lambda) * uniformSplit;
		if (split < outSplits[i - 1] + 0.01f)
		{
			split = outSplits[i - 1] + 0.01f;
		}

		if (split > totalFar)
		{
			split = totalFar;
		}

		outSplits[i] = split;
		if (!(split > outSplits[i - 1]))
		{
			WarnCascadeSplitsOnce(
				"Shadow cascade splits are degenerate for this camera "
				"range");
			return false;
		}
	}

	if (!(outSplits[cascadeCount - 1] < totalFar))
	{
		WarnCascadeSplitsOnce(
			"Shadow cascade splits are degenerate for this camera range");
		return false;
	}

	return true;
}

CMaterial* CShadowResources::GetCastMaterialFor(
	CMaterial* pMaterial,
	const CVector4& cutoffFadeOffset,
	bool useWind) const
{
	if (!pMaterial)
	{
		if (m_pCastMaterial.IsValid())
		{
			m_pCastMaterial->SetFloat("Wind", 0.0f);
		}

		return m_pCastMaterial.Get();
	}

	if (pMaterial->GetShader().IsValid() &&
		(strcmp(
			pMaterial->GetShader()->GetName(),
			"lighting/Terrain") == 0 ||
		strcmp(
			pMaterial->GetShader()->GetName(),
			"lighting/TerrainNear") == 0))
	{
		if (!m_pTerrainCastMaterial.IsValid())
		{
			return nullptr;
		}

		CMaterial* pTerrainCastMaterial = m_pTerrainCastMaterial.Get();
		pTerrainCastMaterial->SetCullMode(pMaterial->GetCullMode());
		pTerrainCastMaterial->SetFloat(
			"MorphStart",
			pMaterial->GetFloat("MorphStart", 0.0f));
		pTerrainCastMaterial->SetFloat(
			"MorphEnd",
			pMaterial->GetFloat("MorphEnd", 0.0f));

		return pTerrainCastMaterial;
	}

	CMaterial* pCastMaterial = m_pCastMaterial.Get();
	if (!pCastMaterial)
	{
		return pCastMaterial;
	}

	pCastMaterial->SetCullMode(pMaterial->GetCullMode());
	pCastMaterial->SetFloat(
		"Wind",
		useWind ? pMaterial->GetFloat("Wind", 0.0f) : 0.0f);
	pCastMaterial->SetFloat(
		"DistanceFade",
		pMaterial->GetFloat("DistanceFade", 0.0f));
	if (!m_pCutoutCastMaterial.IsValid() ||
		pMaterial->GetRenderQueue() != RenderQueue_t::Cutoff ||
		!pMaterial->GetShader().IsValid() ||
		(strcmp(
			pMaterial->GetShader()->GetName(),
			"lighting/LitTexturedCutout") != 0 &&
		strcmp(
			pMaterial->GetShader()->GetName(),
			"lighting/LitTexturedCutoutNormal") != 0) ||
		!pMaterial->GetTexture(MaterialTextureSlot_t::BaseColor).IsValid())
	{
		return pCastMaterial;
	}

	CMaterial* pCutoutCastMaterial = m_pCutoutCastMaterial.Get();
	pCutoutCastMaterial->SetCullMode(pMaterial->GetCullMode());
	pCutoutCastMaterial->SetTexture(
		MaterialTextureSlot_t::BaseColor,
		pMaterial->GetTexture(MaterialTextureSlot_t::BaseColor).Get());
	pCutoutCastMaterial->SetFloat(
		"Cutoff",
		pMaterial->GetFloat("Cutoff", 0.5f));
	pCutoutCastMaterial->SetFloat(
		"CutoffFade",
		pMaterial->GetFloat("CutoffFade", 0.0f));
	pCutoutCastMaterial->SetFloat(
		"Wind",
		useWind ? pMaterial->GetFloat("Wind", 0.0f) : 0.0f);
	pCutoutCastMaterial->SetFloat(
		"DistanceFade",
		pMaterial->GetFloat("DistanceFade", 0.0f));
	pCutoutCastMaterial->SetVector(
		"CutoffFadeOffset",
		cutoffFadeOffset);

	return pCutoutCastMaterial;
}
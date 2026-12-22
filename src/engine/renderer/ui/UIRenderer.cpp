//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/UIRenderer.h"
#include "dbg.h"
#include "config/ConfigVar.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "renderer/text/TextRenderer.h"
#include "renderer/ui/UIBatch.h"
#include "renderer/Renderer.h"
#include "utils/UtlMemory.h"
#include "Matrix4.h"

static CConfigVar s_rFontSize(
	"r_fontsize",
	16.0f,
	ConfigVarArchive,
	4.0f,
	96.0f);

CUIRenderer::CUIRenderer() :
	m_pRenderer(nullptr),
	m_pTextRenderer(nullptr),
	m_Scale(1.0f),
	m_OffsetX(0.0f),
	m_OffsetY(0.0f),
	m_WorldAnchorZ(0.0f),
	m_TextScale(1.0f)
{
}

CUIRenderer::~CUIRenderer()
{
	Shutdown();
}

bool CUIRenderer::Init(IRenderer& renderer)
{
	m_pRenderer = &renderer;

	void* pTextMem = CUtlMemory::Alloc(sizeof(CTextRenderer));
	if (!pTextMem)
	{
		Error("[CUIRenderer::Init] Failed to allocate the text renderer\n");

		return false;
	}

	m_pTextRenderer = new(pTextMem) CTextRenderer(&renderer);
	if (!m_pTextRenderer->Init(s_rFontSize.GetFloat()))
	{
		Error("[CUIRenderer::Init] Failed to initialize the text renderer\n");

		m_pTextRenderer->~CTextRenderer();
		CUtlMemory::Free(pTextMem);
		m_pTextRenderer = nullptr;

		return false;
	}

	m_pUnlitShader = CRef<CShader>::Create(&renderer);
	if (!m_pUnlitShader.IsValid() ||
		!m_pUnlitShader->CreateFromSource("ui/Unlit"))
	{
		Error("[CUIRenderer::Init] Failed to create the UI shader\n");

		Shutdown();

		return false;
	}

	m_pDefaultMaterial = CRef<CMaterial>::Create(&renderer);
	if (!m_pDefaultMaterial.IsValid())
	{
		Error("[CUIRenderer::Init] Failed to create the default material\n");

		Shutdown();

		return false;
	}

	m_pDefaultMaterial->SetShader(m_pUnlitShader.Get());

	if (!m_Batch.Init(renderer, m_pTextRenderer, m_pDefaultMaterial.Get()))
	{
		Error("[CUIRenderer::Init] Failed to initialize the UI batch\n");

		Shutdown();

		return false;
	}

	return true;
}

void CUIRenderer::Shutdown()
{
	m_Batch.Shutdown();

	m_pDefaultMaterial.Reset();
	m_pUnlitShader.Reset();

	if (m_pTextRenderer)
	{
		m_pTextRenderer->Shutdown();
		m_pTextRenderer->~CTextRenderer();
		CUtlMemory::Free(m_pTextRenderer);
		m_pTextRenderer = nullptr;
	}

	m_pRenderer = nullptr;
}

Viewport_t CUIRenderer::GetRendererViewport() const
{
	if (m_pRenderer)
	{
		return m_pRenderer->GetViewport();
	}

	return Viewport_t(
		0.0f,
		0.0f,
		float32(GetViewportWidth()),
		float32(GetViewportHeight()));
}

uint32 CUIRenderer::GetViewportWidth() const
{
	return m_Batch.GetViewportWidth();
}

uint32 CUIRenderer::GetViewportHeight() const
{
	return m_Batch.GetViewportHeight();
}

void CUIRenderer::SetSpaceTransform(
	float32 scale,
	float32 offsetX,
	float32 offsetY)
{
	m_Scale = scale;
	m_OffsetX = offsetX;
	m_OffsetY = offsetY;
}

void CUIRenderer::SetDrawColor(const CColor& color)
{
	m_Batch.SetDrawColor(color);
}

CColor CUIRenderer::GetDrawColor() const
{
	return m_Batch.GetDrawColor();
}

void CUIRenderer::SetMaterial(CMaterial* pMaterial)
{
	m_Batch.SetMaterial(pMaterial ? pMaterial : m_pDefaultMaterial.Get());
}

void CUIRenderer::SetClipRect(int32 x0, int32 y0, int32 x1, int32 y1)
{
	m_Batch.SetClipRect(
		int32(m_OffsetX + float32(x0) * m_Scale),
		int32(m_OffsetY + float32(y0) * m_Scale),
		int32(m_OffsetX + float32(x1) * m_Scale),
		int32(m_OffsetY + float32(y1) * m_Scale));
}

void CUIRenderer::ResetClipRect()
{
	m_Batch.ResetClipRect();
}

CFontHandle CUIRenderer::LoadFont(
	const char* pName,
	const char* pAtlasFilename,
	const char* pMetricsFilename)
{
	return m_pTextRenderer
		? m_pTextRenderer->LoadFont(pName, pAtlasFilename, pMetricsFilename)
		: s_InvalidFontHandle;
}

bool CUIRenderer::SetFont(CFontHandle hFont)
{
	return m_pTextRenderer ? m_pTextRenderer->SetFont(hFont) : false;
}

bool CUIRenderer::SetFontByName(const char* pName)
{
	return m_pTextRenderer ? m_pTextRenderer->SetFontByName(pName) : false;
}

void CUIRenderer::SetDefaultFont(CFontHandle hFont)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetDefaultFont(hFont);
		m_pTextRenderer->ResetFont();
	}
}

CFontHandle CUIRenderer::GetCurrentFont() const
{
	return m_pTextRenderer
		? m_pTextRenderer->GetCurrentFont() : s_InvalidFontHandle;
}

CFontHandle CUIRenderer::GetFontByName(const char* pName) const
{
	return m_pTextRenderer
		? m_pTextRenderer->GetFontByName(pName) : s_InvalidFontHandle;
}

CFontHandle CUIRenderer::GetDefaultFont() const
{
	return m_pTextRenderer
		? m_pTextRenderer->GetDefaultFont() : s_InvalidFontHandle;
}

void CUIRenderer::SetWorldAnchorDepth(float32 ndcZ)
{
	m_WorldAnchorZ = -ndcZ;
	m_Batch.SetDepthTest(true);
}

void CUIRenderer::ClearWorldAnchorDepth()
{
	m_WorldAnchorZ = 0.0f;
	m_Batch.SetDepthTest(false);
}

void CUIRenderer::SetTextScale(float32 scale)
{
	m_TextScale = scale > 0.0f ? scale : 1.0f;
}

void CUIRenderer::SetFontSize(float32 size)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetFontSize(size * m_TextScale);
	}
}

float32 CUIRenderer::GetFontSize() const
{
	if (!m_pTextRenderer)
	{
		return 0.0f;
	}

	float32 scale = m_TextScale > 0.0f ? m_TextScale : 1.0f;

	return m_pTextRenderer->GetFontSize() / scale;
}

float32 CUIRenderer::GetBaseFontSize() const
{
	return s_rFontSize.GetFloat();
}

float32 CUIRenderer::GetTextAscent() const
{
	return m_pTextRenderer ? m_pTextRenderer->GetTextAscent() : 0.0f;
}

float32 CUIRenderer::GetTextDescent() const
{
	return m_pTextRenderer ? m_pTextRenderer->GetTextDescent() : 0.0f;
}

void CUIRenderer::SetTextSoftness(float32 softness)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetTextSoftness(softness);
	}
}

float32 CUIRenderer::GetTextSoftness() const
{
	return m_pTextRenderer
		? m_pTextRenderer->GetTextSoftness()
		: CTextRenderer::s_DefaultSoftness;
}

void CUIRenderer::SetLetterSpacing(float32 spacing)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetLetterSpacing(spacing);
	}
}

float32 CUIRenderer::GetLetterSpacing() const
{
	return m_pTextRenderer ? m_pTextRenderer->GetLetterSpacing() : 0.0f;
}

void CUIRenderer::SetLineSpacing(float32 spacing)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetLineSpacing(spacing);
	}
}

float32 CUIRenderer::GetLineSpacing() const
{
	return m_pTextRenderer ? m_pTextRenderer->GetLineSpacing() : 0.0f;
}

float32 CUIRenderer::MeasureTextWidth(const char* pText) const
{
	return m_pTextRenderer ? m_pTextRenderer->MeasureTextWidth(pText) : 0.0f;
}

float32 CUIRenderer::MeasureTextHeight(const char* pText) const
{
	return m_pTextRenderer ? m_pTextRenderer->MeasureTextHeight(pText) : 0.0f;
}

void CUIRenderer::DrawFilledRect(int32 x0, int32 y0, int32 x1, int32 y1)
{
	uint32 packedColor = CColor::PackColor(m_Batch.GetDrawColor());

	UnlitVertex_t vertices[4];
	for (int32 i = 0; i < 4; i++)
	{
		vertices[i].m_Color = packedColor;
		vertices[i].m_Z = m_WorldAnchorZ;
	}

	vertices[0].m_X = float32(x0);
	vertices[0].m_Y = float32(y0);
	vertices[0].m_U = 0.0f;
	vertices[0].m_V = 0.0f;

	vertices[1].m_X = float32(x1);
	vertices[1].m_Y = float32(y0);
	vertices[1].m_U = 1.0f;
	vertices[1].m_V = 0.0f;

	vertices[2].m_X = float32(x1);
	vertices[2].m_Y = float32(y1);
	vertices[2].m_U = 1.0f;
	vertices[2].m_V = 1.0f;

	vertices[3].m_X = float32(x0);
	vertices[3].m_Y = float32(y1);
	vertices[3].m_U = 0.0f;
	vertices[3].m_V = 1.0f;

	m_Batch.AddShape(vertices);
}

void CUIRenderer::DrawTexturedRect(
	CMaterial* pMaterial,
	int32 x0,
	int32 y0,
	int32 x1,
	int32 y1)
{
	CMaterial* pPreviousMaterial = m_Batch.GetMaterial();
	SetMaterial(pMaterial);
	DrawFilledRect(x0, y0, x1, y1);
	SetMaterial(pPreviousMaterial);
}

void CUIRenderer::DrawText(const char* pText, float32 x, float32 y)
{
	if (m_pTextRenderer && pText)
	{
		const float32 invScale = m_Scale > 0.0f ? 1.0f / m_Scale : 1.0f;
		m_Batch.AddText();
		m_pTextRenderer->DrawText(
			pText,
			x,
			y,
			m_Batch.GetDrawColor(),
			CColor::Black,
			0.0f,
			m_pTextRenderer->GetTextSoftness(),
			m_WorldAnchorZ,
			invScale);
	}
}

void CUIRenderer::DrawTextOutline(
	const char* pText,
	float32 x,
	float32 y,
	const CColor& outlineColor,
	float32 outlineWidth)
{
	if (m_pTextRenderer && pText)
	{
		const float32 invScale = m_Scale > 0.0f ? 1.0f / m_Scale : 1.0f;
		m_Batch.AddText();
		m_pTextRenderer->DrawText(
			pText,
			x,
			y,
			m_Batch.GetDrawColor(),
			outlineColor,
			outlineWidth,
			m_pTextRenderer->GetTextSoftness(),
			m_WorldAnchorZ,
			invScale);
	}
}

void CUIRenderer::BeginFrame(const CMatrix4& projection)
{
	m_WorldAnchorZ = 0.0f;
	m_TextScale = 1.0f;
	if (!m_pRenderer)
	{
		return;
	}

	m_Batch.BeginFrame(projection);

	if (m_pTextRenderer)
	{
		m_pTextRenderer->ResetFont();
		m_pTextRenderer->BeginTextBatch(projection);
	}
}

void CUIRenderer::EndFrame()
{
	m_Batch.Flush();

	if (m_pRenderer)
	{
		DepthStencilState_t depthState;
		depthState.m_IsDepthTest = false;
		depthState.m_IsDepthWrite = false;
		m_pRenderer->SetDepthStencilState(depthState);
		m_pRenderer->SetScissor(Rect_t(
			0,
			0,
			m_Batch.GetViewportWidth(),
			m_Batch.GetViewportHeight()));
	}
}
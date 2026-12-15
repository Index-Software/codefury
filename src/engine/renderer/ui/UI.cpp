//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "UI.h"
#include "dbg.h"
#include "config/ConfigVar.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "renderer/text/TextRenderer.h"
#include "renderer/ui/UIBatch.h"
#include "renderer/Renderer.h"
#include "utils/UtlMemory.h"
#include "Matrix4.h"
#include "Maths.h"

static CConfigVar s_rFontSize(
	"r_fontsize",
	24.0f,
	ConfigVarArchive,
	4.0f,
	96.0f);

CUI::CUI() :
	m_pRenderer(CF_NULL),
	m_pTextRenderer(CF_NULL),
	m_ReferenceWidth(0.0f),
	m_ReferenceHeight(0.0f),
	m_ReferenceMode(ReferenceMode_t::Auto),
	m_Width(0.0f),
	m_Height(0.0f),
	m_Scale(1.0f),
	m_OffsetX(0.0f),
	m_OffsetY(0.0f)
{
}

CUI::~CUI()
{
	Shutdown();
}

bool CUI::Init(IRenderer& renderer)
{
	m_pRenderer = &renderer;

	void* pTextMem = CUtlMemory::Alloc(sizeof(CTextRenderer));
	if (!pTextMem)
	{
		return false;
	}

	m_pTextRenderer = new(pTextMem) CTextRenderer(&renderer);
	if (!m_pTextRenderer->Init(s_rFontSize.GetFloat()))
	{
		m_pTextRenderer->~CTextRenderer();
		CUtlMemory::Free(pTextMem);
		m_pTextRenderer = CF_NULL;

		return false;
	}

	m_pUnlitShader = CRef<CShader>::Create(&renderer);
	if (!m_pUnlitShader.IsValid() ||
		!m_pUnlitShader->CreateFromSource("ui/Unlit"))
	{
		Error("[CUI::Init] Failed to create the UI shader\n");

		Shutdown();

		return false;
	}

	m_pDefaultMaterial = CRef<CMaterial>::Create(&renderer);
	if (!m_pDefaultMaterial.IsValid())
	{
		Shutdown();

		return false;
	}

	m_pDefaultMaterial->SetShader(m_pUnlitShader.Get());

	if (!m_Batch.Init(renderer, m_pTextRenderer, m_pDefaultMaterial.Get()))
	{
		Shutdown();

		return false;
	}

	return true;
}

void CUI::Shutdown()
{
	m_Batch.Shutdown();

	m_pDefaultMaterial.Reset();
	m_pUnlitShader.Reset();

	if (m_pTextRenderer)
	{
		m_pTextRenderer->Shutdown();
		m_pTextRenderer->~CTextRenderer();
		CUtlMemory::Free(m_pTextRenderer);
		m_pTextRenderer = CF_NULL;
	}

	m_pRenderer = CF_NULL;
}

Rect_t CUI::GetViewport() const
{
	return Rect_t(0, 0, GetViewportWidth(), GetViewportHeight());
}

uint32 CUI::GetViewportWidth() const
{
	if (m_ReferenceWidth > 0.0f)
	{
		return uint32(m_ReferenceWidth);
	}

	return m_Batch.GetViewportWidth();
}

uint32 CUI::GetViewportHeight() const
{
	if (m_ReferenceHeight > 0.0f)
	{
		return uint32(m_ReferenceHeight);
	}

	return m_Batch.GetViewportHeight();
}

uint32 CUI::GetScreenWidth() const
{
	return m_Batch.GetViewportWidth();
}

uint32 CUI::GetScreenHeight() const
{
	return m_Batch.GetViewportHeight();
}

void CUI::SetReferenceResolution(float32 width, float32 height)
{
	if (width <= 0.0f || height <= 0.0f)
	{
		ClearReferenceResolution();

		return;
	}

	m_ReferenceWidth = width;
	m_ReferenceHeight = height;
	m_ReferenceMode = ReferenceMode_t::Explicit;
}

void CUI::ClearReferenceResolution()
{
	m_ReferenceWidth = 0.0f;
	m_ReferenceHeight = 0.0f;
	m_ReferenceMode = ReferenceMode_t::Exact;
}

void CUI::SetDrawColor(const CColor& color)
{
	m_Batch.SetDrawColor(color);
}

CColor CUI::GetDrawColor() const
{
	return m_Batch.GetDrawColor();
}

void CUI::SetMaterial(CMaterial* pMaterial)
{
	m_Batch.SetMaterial(pMaterial ? pMaterial : m_pDefaultMaterial.Get());
}

void CUI::SetClipRect(int32 x0, int32 y0, int32 x1, int32 y1)
{
	m_Batch.SetClipRect(
		int32(m_OffsetX + float32(x0) * m_Scale),
		int32(m_OffsetY + float32(y0) * m_Scale),
		int32(m_OffsetX + float32(x1) * m_Scale),
		int32(m_OffsetY + float32(y1) * m_Scale));
}

void CUI::ResetClipRect()
{
	m_Batch.ResetClipRect();
}

CFontHandle CUI::LoadFont(
	const char* pName,
	const char* pAtlasFilename,
	const char* pMetricsFilename)
{
	return m_pTextRenderer
		? m_pTextRenderer->LoadFont(pName, pAtlasFilename, pMetricsFilename)
		: s_InvalidFontHandle;
}

bool CUI::SetFont(CFontHandle hFont)
{
	return m_pTextRenderer ? m_pTextRenderer->SetFont(hFont) : false;
}

bool CUI::SetFontByName(const char* pName)
{
	return m_pTextRenderer ? m_pTextRenderer->SetFontByName(pName) : false;
}

void CUI::SetDefaultFont(CFontHandle hFont)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetDefaultFont(hFont);
		m_pTextRenderer->ResetFont();
	}
}

CFontHandle CUI::GetCurrentFont() const
{
	return m_pTextRenderer
		? m_pTextRenderer->GetCurrentFont() : s_InvalidFontHandle;
}

void CUI::SetFontSize(float32 size)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetFontSize(size);
	}
}

float32 CUI::GetFontSize() const
{
	return m_pTextRenderer ? m_pTextRenderer->GetFontSize() : 0.0f;
}

float32 CUI::GetBaseFontSize() const
{
	return s_rFontSize.GetFloat();
}

void CUI::SetTextSoftness(float32 softness)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetTextSoftness(softness);
	}
}

float32 CUI::GetTextSoftness() const
{
	return m_pTextRenderer
		? m_pTextRenderer->GetTextSoftness()
		: CTextRenderer::s_DefaultSoftness;
}

void CUI::SetLetterSpacing(float32 spacing)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetLetterSpacing(spacing);
	}
}

float32 CUI::GetLetterSpacing() const
{
	return m_pTextRenderer ? m_pTextRenderer->GetLetterSpacing() : 0.0f;
}

void CUI::SetLineSpacing(float32 spacing)
{
	if (m_pTextRenderer)
	{
		m_pTextRenderer->SetLineSpacing(spacing);
	}
}

float32 CUI::GetLineSpacing() const
{
	return m_pTextRenderer ? m_pTextRenderer->GetLineSpacing() : 0.0f;
}

float32 CUI::MeasureTextWidth(const char* pText) const
{
	return m_pTextRenderer ? m_pTextRenderer->MeasureTextWidth(pText) : 0.0f;
}

float32 CUI::MeasureTextHeight(const char* pText) const
{
	return m_pTextRenderer ? m_pTextRenderer->MeasureTextHeight(pText) : 0.0f;
}

void CUI::DrawFilledRect(int32 x0, int32 y0, int32 x1, int32 y1)
{
	uint32 packedColor = CColor::PackColor(m_Batch.GetDrawColor());

	UnlitVertex_t vertices[4];
	for (int32 i = 0; i < 4; i++)
	{
		vertices[i].m_Color = packedColor;
		vertices[i].m_Z = 0.0f;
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

void CUI::DrawTexturedRect(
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

void CUI::DrawOutlinedRect(int32 x0, int32 y0, int32 x1, int32 y1)
{
	DrawFilledRect(x0, y0, x1, y0 + 2);
	DrawFilledRect(x0, y1 - 2, x1, y1);
	DrawFilledRect(x0, y0, x0 + 2, y1);
	DrawFilledRect(x1 - 2, y0, x1, y1);
}

void CUI::DrawLine(int32 x0, int32 y0, int32 x1, int32 y1)
{
	float32 dx = float32(x1 - x0);
	float32 dy = float32(y1 - y0);
	float32 len = CMaths::Sqrt(dx * dx + dy * dy);
	if (len < 0.001f)
	{
		return;
	}

	// Expands the line into a quad offset half a pixel perpendicular,
	// giving a 1px line
	float32 nx = -dy / len * 0.5f;
	float32 ny = dx / len * 0.5f;

	uint32 packedColor = CColor::PackColor(m_Batch.GetDrawColor());

	UnlitVertex_t vertices[4];
	for (int32 i = 0; i < 4; i++)
	{
		vertices[i].m_Color = packedColor;
		vertices[i].m_Z = 0.0f;
		vertices[i].m_U = 0.0f;
		vertices[i].m_V = 0.0f;
	}

	vertices[0].m_X = float32(x0) + nx;
	vertices[0].m_Y = float32(y0) + ny;

	vertices[1].m_X = float32(x0) - nx;
	vertices[1].m_Y = float32(y0) - ny;

	vertices[2].m_X = float32(x1) - nx;
	vertices[2].m_Y = float32(y1) - ny;

	vertices[3].m_X = float32(x1) + nx;
	vertices[3].m_Y = float32(y1) + ny;

	m_Batch.AddShape(vertices);
}

void CUI::DrawText(const char* pText, float32 x, float32 y)
{
	if (m_pTextRenderer && pText)
	{
		m_Batch.AddText();
		m_pTextRenderer->DrawText(
			pText,
			x,
			y,
			m_Batch.GetDrawColor(),
			CColor::Black,
			0.0f,
			m_pTextRenderer->GetTextSoftness() / m_Scale);
	}
}

void CUI::DrawTextOutline(
	const char* pText,
	float32 x,
	float32 y,
	const CColor& outlineColor,
	float32 outlineWidth)
{
	if (m_pTextRenderer && pText)
	{
		m_Batch.AddText();
		m_pTextRenderer->DrawText(
			pText,
			x,
			y,
			m_Batch.GetDrawColor(),
			outlineColor,
			outlineWidth,
			m_pTextRenderer->GetTextSoftness() / m_Scale);
	}
}

void CUI::DrawTextAligned(
	const char* pText,
	float32 x,
	float32 y,
	float32 align)
{
	if (!pText)
	{
		return;
	}

	DrawText(pText, x - align * MeasureTextWidth(pText), y);
}

void CUI::DrawTextRight(const char* pText, float32 x, float32 y)
{
	DrawTextAligned(pText, x, y, 1.0f);
}

void CUI::DrawTextCentered(const char* pText, float32 x, float32 y)
{
	DrawTextAligned(pText, x, y, 0.5f);
}

float32 CUI::FitTextSize(const char* pText, float32 size, float32 maxWidth)
{
	float32 previousSize = GetFontSize();
	float32 fittedSize = size;

	SetFontSize(size);
	if (maxWidth <= 0.0f)
	{
		fittedSize = 0.0f;
	}
	else
	{
		float32 width = MeasureTextWidth(pText);
		if (width > maxWidth && width > 0.0f)
		{
			fittedSize = size * maxWidth / width;
		}
	}
	SetFontSize(previousSize);

	return fittedSize;
}

void CUI::DrawTextWrapped(
	const char* pText,
	float32 x,
	float32 y,
	float32 maxWidth)
{
	if (!pText || maxWidth <= 0.0f || pText[0] == '\0')
	{
		return;
	}

	float32 lineHeight = MeasureTextHeight(" ");
	if (lineHeight <= 0.0f)
	{
		lineHeight = GetFontSize();
	}

	CFixedString line;
	float32 lineY = y;
	const char* pCursor = pText;

	while (true)
	{
		const char* pWordStart = pCursor;
		while (*pCursor != '\0' && *pCursor != ' ')
		{
			pCursor++;
		}

		const char* pRest = pWordStart;
		int32 restLength = int32(pCursor - pWordStart);

		while (restLength > 0)
		{
			CFixedString segment;
			segment.Assign(pRest, size_t(restLength));

			CFixedString candidate =
				line.IsEmpty() ? segment : line + " " + segment;
			if (MeasureTextWidth(candidate.c_str()) <= maxWidth)
			{
				line = candidate.c_str();
				restLength = 0;
			}
			else if (!line.IsEmpty())
			{
				DrawText(line.c_str(), x, lineY);
				lineY += lineHeight;
				line.Clear();
			}
			else
			{
				int32 fit = 1;
				while (fit < restLength)
				{
					CFixedString prefix;
					prefix.Assign(pRest, size_t(fit + 1));
					if (MeasureTextWidth(prefix.c_str()) > maxWidth)
					{
						break;
					}
					fit++;
				}

				CFixedString drawn;
				drawn.Assign(pRest, size_t(fit));
				DrawText(drawn.c_str(), x, lineY);
				lineY += lineHeight;
				pRest += fit;
				restLength -= fit;
			}
		}

		if (*pCursor == '\0')
		{
			break;
		}
		pCursor++;
	}

	if (!line.IsEmpty())
	{
		DrawText(line.c_str(), x, lineY);
	}
}

void CUI::DrawTextAnchored(
	const char* pText,
	Anchor_t::Enum anchor,
	float32 x,
	float32 y)
{
	if (!m_pTextRenderer || !pText)
	{
		return;
	}

	AnchoredPosition_t position = GetAnchoredPosition(pText, anchor, x, y);

	DrawText(pText, position.m_X, position.m_Y);
}

void CUI::DrawTextAnchoredOutline(
	const char* pText,
	Anchor_t::Enum anchor,
	float32 x,
	float32 y,
	const CColor& outlineColor,
	float32 outlineWidth)
{
	if (!m_pTextRenderer || !pText)
	{
		return;
	}

	AnchoredPosition_t position = GetAnchoredPosition(pText, anchor, x, y);

	DrawTextOutline(
		pText,
		position.m_X,
		position.m_Y,
		outlineColor,
		outlineWidth);
}

void CUI::BeginDraw()
{
	if (!m_pRenderer)
	{
		return;
	}

	Viewport_t viewport = m_pRenderer->GetViewport();
	float32 viewportWidth = float32(viewport.m_Width);
	float32 viewportHeight = float32(viewport.m_Height);

	if (m_ReferenceMode == ReferenceMode_t::Auto &&
		!(m_ReferenceWidth > 0.0f && m_ReferenceHeight > 0.0f) &&
		viewportWidth > 0.0f &&
		viewportHeight > 0.0f)
	{
		m_ReferenceWidth = viewportWidth;
		m_ReferenceHeight = viewportHeight;
		m_ReferenceMode = ReferenceMode_t::Explicit;
	}

	if (m_ReferenceWidth > 0.0f && m_ReferenceHeight > 0.0f)
	{
		m_Width = m_ReferenceWidth;
		m_Height = m_ReferenceHeight;
		m_Scale = CMaths::Min(
			viewportWidth / m_Width,
			viewportHeight / m_Height);
		m_OffsetX = (viewportWidth - m_Width * m_Scale) * 0.5f;
		m_OffsetY = (viewportHeight - m_Height * m_Scale) * 0.5f;
	}
	else
	{
		m_Width = viewportWidth;
		m_Height = viewportHeight;
		m_Scale = 1.0f;
		m_OffsetX = 0.0f;
		m_OffsetY = 0.0f;
	}

	float32 marginX = m_OffsetX / m_Scale;
	float32 marginY = m_OffsetY / m_Scale;
	BeginBatch(CMaths::Orthographic(
		-marginX,
		m_Width + marginX,
		-marginY,
		m_Height + marginY,
		-1.0f,
		1.0f));
}

void CUI::EndDraw()
{
	m_Batch.Flush();

	if (m_pRenderer)
	{
		m_pRenderer->SetScissor(Rect_t(
			0,
			0,
			m_Batch.GetViewportWidth(),
			m_Batch.GetViewportHeight()));
	}
}

AnchoredPosition_t CUI::GetAnchoredPosition(
	const char* pText,
	Anchor_t::Enum anchor,
	float32 x,
	float32 y) const
{
	float32 textWidth = 0.0f;
	float32 ascent = 0.0f;
	float32 descent = 0.0f;
	float32 drop = 0.0f;
	if (m_pTextRenderer)
	{
		textWidth = m_pTextRenderer->MeasureTextWidth(pText);
		ascent = m_pTextRenderer->GetTextAscent();
		descent = m_pTextRenderer->GetTextDescent();
		drop = m_pTextRenderer->MeasureTextHeight(pText) -
			m_pTextRenderer->GetTextLineHeight();
	}

	float32 width = m_Width;
	float32 height = m_Height;

	float32 leftX = x;
	float32 centerX = width * 0.5f + x - textWidth * 0.5f;
	float32 rightX = width - x - textWidth;

	float32 bottomY = y + descent + drop;
	float32 centerY = height * 0.5f + y - (ascent - descent - drop) * 0.5f;
	float32 topY = height - y - ascent;

	AnchoredPosition_t position;

	switch (anchor)
	{
	case Anchor_t::TopLeft:
		position.m_X = leftX;
		position.m_Y = topY;

		break;
	case Anchor_t::Top:
		position.m_X = centerX;
		position.m_Y = topY;

		break;
	case Anchor_t::TopRight:
		position.m_X = rightX;
		position.m_Y = topY;

		break;
	case Anchor_t::Left:
		position.m_X = leftX;
		position.m_Y = centerY;

		break;
	case Anchor_t::Center:
		position.m_X = centerX;
		position.m_Y = centerY;

		break;
	case Anchor_t::Right:
		position.m_X = rightX;
		position.m_Y = centerY;

		break;
	case Anchor_t::BottomLeft:
		position.m_X = leftX;
		position.m_Y = bottomY;

		break;
	case Anchor_t::Bottom:
		position.m_X = centerX;
		position.m_Y = bottomY;

		break;
	case Anchor_t::BottomRight:
		position.m_X = rightX;
		position.m_Y = bottomY;

		break;
	default:
		position.m_X = leftX;
		position.m_Y = bottomY;

		break;
	}

	return position;
}

void CUI::BeginBatch(const CMatrix4& projection)
{
	m_Batch.BeginFrame(projection);

	if (m_pTextRenderer)
	{
		m_pTextRenderer->ResetFont();
		m_pTextRenderer->BeginTextBatch(projection);
	}
}
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/widgets/TextWidget.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/UILayoutData.h"
#include "dbg.h"
#include <string.h>

CTextWidget::CTextWidget() :
	m_Color(1.0f, 1.0f, 1.0f, 1.0f),
	m_OutlineColor(0.0f, 0.0f, 0.0f, 1.0f),
	m_FontSize(0.0f),
	m_OutlineWidth(0.0f),
	m_LetterSpacing(0.0f),
	m_MaxWidth(0.0f),
	m_hFont(s_InvalidFontHandle),
	m_Align(WidgetAlign_t::Left),
	m_WrappedLineHeight(0.0f),
	m_hWrappedFont(s_InvalidFontHandle),
	m_WrappedFontSize(0.0f),
	m_WrappedMaxWidth(0.0f)
{
}

void CTextWidget::SetText(const char* pText)
{
	const char* pNewText = pText ? pText : "";
	if (strcmp(m_Text.c_str(), pNewText) == 0)
	{
		return;
	}

	m_Text = pNewText;
	SetLayoutDirty();
}

const char* CTextWidget::GetText() const
{
	return m_Text.c_str();
}

void CTextWidget::SetFont(CFontHandle hFont)
{
	m_hFont = hFont;
	SetLayoutDirty();
}

CFontHandle CTextWidget::GetFont() const
{
	return m_hFont;
}

void CTextWidget::SetFontSize(float32 size)
{
	m_FontSize = size;
	SetLayoutDirty();
}

float32 CTextWidget::GetFontSize() const
{
	return m_FontSize;
}

void CTextWidget::SetColor(const CColor& color)
{
	m_Color = color;
}

CColor CTextWidget::GetColor() const
{
	return m_Color;
}

void CTextWidget::SetAlign(WidgetAlign_t::Enum align)
{
	m_Align = align;
}

WidgetAlign_t::Enum CTextWidget::GetAlign() const
{
	return m_Align;
}

void CTextWidget::SetOutlineColor(const CColor& color)
{
	m_OutlineColor = color;
}

CColor CTextWidget::GetOutlineColor() const
{
	return m_OutlineColor;
}

void CTextWidget::SetOutlineWidth(float32 width)
{
	m_OutlineWidth = width;
}

float32 CTextWidget::GetOutlineWidth() const
{
	return m_OutlineWidth;
}

void CTextWidget::SetLetterSpacing(float32 spacing)
{
	m_LetterSpacing = spacing;
	SetLayoutDirty();
}

float32 CTextWidget::GetLetterSpacing() const
{
	return m_LetterSpacing;
}

void CTextWidget::SetMaxWidth(float32 width)
{
	m_MaxWidth = width;
	SetLayoutDirty();
}

float32 CTextWidget::GetMaxWidth() const
{
	return m_MaxWidth;
}

bool CTextWidget::ApplyUIProperty(
	const char* pName,
	const UIValue_t& value)
{
	if (strcmp(pName, "text") == 0)
	{
		if (value.m_Kind != UIValueKind_t::String)
		{
			return false;
		}

		SetText(value.m_String.c_str());

		return true;
	}

	if (strcmp(pName, "fontName") == 0)
	{
		if (value.m_Kind != UIValueKind_t::String)
		{
			return false;
		}

		m_FontName = value.m_String;
		SetLayoutDirty();

		return true;
	}

	if (strcmp(pName, "fontSize") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Float)
		{
			return false;
		}

		SetFontSize(value.m_Floats[0]);

		return true;
	}

	if (strcmp(pName, "color") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Color)
		{
			return false;
		}

		SetColor(CColor(
			value.m_Floats[0],
			value.m_Floats[1],
			value.m_Floats[2],
			value.m_Floats[3]));

		return true;
	}

	if (strcmp(pName, "align") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Int32 ||
			value.m_Int < 0 ||
			value.m_Int >= int32(WidgetAlign_t::Count))
		{
			return false;
		}

		SetAlign(WidgetAlign_t::Enum(value.m_Int));

		return true;
	}

	if (strcmp(pName, "outlineColor") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Color)
		{
			return false;
		}

		SetOutlineColor(CColor(
			value.m_Floats[0],
			value.m_Floats[1],
			value.m_Floats[2],
			value.m_Floats[3]));

		return true;
	}

	if (strcmp(pName, "outlineWidth") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Float)
		{
			return false;
		}

		SetOutlineWidth(value.m_Floats[0]);

		return true;
	}

	if (strcmp(pName, "letterSpacing") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Float)
		{
			return false;
		}

		SetLetterSpacing(value.m_Floats[0]);

		return true;
	}

	if (strcmp(pName, "maxWidth") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Float)
		{
			return false;
		}

		SetMaxWidth(value.m_Floats[0]);

		return true;
	}

	return CWidget::ApplyUIProperty(pName, value);
}

bool CTextWidget::ResolveFontName(CUIRenderer& ui)
{
	if (m_FontName.IsEmpty())
	{
		return true;
	}

	const CFontHandle hFont = ui.GetFontByName(m_FontName.c_str());
	if (hFont == s_InvalidFontHandle)
	{
		Error(
			"[CTextWidget::ResolveFontName] field "
			"\"fontName\": font '%s' is not loaded\n",
			m_FontName.c_str());

		return false;
	}

	m_hFont = hFont;
	SetLayoutDirty();

	return true;
}

void CTextWidget::MeasureContent(
	CUIRenderer& ui,
	float32& outWidth,
	float32& outHeight) const
{
	CFontHandle previousFont = ui.GetCurrentFont();
	float32 previousSize = ui.GetFontSize();
	float32 previousSpacing = ui.GetLetterSpacing();
	CFontHandle hFont = m_hFont != s_InvalidFontHandle
		? m_hFont : ui.GetDefaultFont();
	if (hFont != s_InvalidFontHandle)
	{
		ui.SetFont(hFont);
	}

	float32 fontSize = m_FontSize > 0.0f
		? m_FontSize : ui.GetBaseFontSize();
	ui.SetFontSize(fontSize);
	ui.SetLetterSpacing(m_LetterSpacing);
	outWidth = ui.MeasureTextWidth(m_Text.c_str());
	outHeight = ui.MeasureTextHeight(m_Text.c_str());
	BuildWrappedLines(ui, hFont, fontSize);
	ui.SetLetterSpacing(previousSpacing);
	ui.SetFontSize(previousSize);
	if (previousFont != s_InvalidFontHandle)
	{
		ui.SetFont(previousFont);
	}
	else
	{
		ui.SetFont(ui.GetDefaultFont());
	}
}

void CTextWidget::Draw(CUIRenderer& ui) const
{
	if (m_Text.IsEmpty())
	{
		return;
	}

	CFontHandle previousFont = ui.GetCurrentFont();
	float32 previousSize = ui.GetFontSize();
	float32 previousSpacing = ui.GetLetterSpacing();
	CColor previousColor = ui.GetDrawColor();
	CFontHandle hFont = m_hFont != s_InvalidFontHandle
		? m_hFont : ui.GetDefaultFont();
	if (hFont != s_InvalidFontHandle)
	{
		ui.SetFont(hFont);
	}

	float32 fontSize = m_FontSize > 0.0f
		? m_FontSize : ui.GetBaseFontSize();
	ui.SetFontSize(fontSize);
	ui.SetLetterSpacing(m_LetterSpacing);
	ui.SetDrawColor(m_Color);
	float32 ascent = ui.GetTextAscent();
	float32 descent = ui.GetTextDescent();
	float32 baselineY = m_RectY +
		(m_RectHeight - (ascent + descent)) * 0.5f + descent;
	if (m_MaxWidth > 0.0f)
	{
		if (m_hWrappedFont != hFont ||
			m_WrappedFontSize != fontSize ||
			m_WrappedMaxWidth != m_MaxWidth ||
			strcmp(m_WrappedText.c_str(), m_Text.c_str()) != 0)
		{
			BuildWrappedLines(ui, hFont, fontSize);
		}

		float32 lineY = baselineY;
		for (int32 i = 0; i < m_WrappedLines.Count(); i++)
		{
			ui.DrawText(m_WrappedLines[i].c_str(), m_RectX, lineY);
			lineY += m_WrappedLineHeight;
		}
	}
	else
	{
		float32 align = m_Align == WidgetAlign_t::Center
			? 0.5f
			: (m_Align == WidgetAlign_t::Right ? 1.0f : 0.0f);
		float32 x = m_RectX + align * m_RectWidth;
		if (m_OutlineWidth > 0.0f)
		{
			ui.DrawTextOutline(
				m_Text.c_str(),
				x - align * ui.MeasureTextWidth(m_Text.c_str()),
				baselineY,
				m_OutlineColor,
				m_OutlineWidth);
		}
		else
		{
			ui.DrawText(
				m_Text.c_str(),
				x - align * ui.MeasureTextWidth(m_Text.c_str()),
				baselineY);
		}
	}

	ui.SetDrawColor(previousColor);
	ui.SetLetterSpacing(previousSpacing);
	ui.SetFontSize(previousSize);
	if (previousFont != s_InvalidFontHandle)
	{
		ui.SetFont(previousFont);
	}
	else
	{
		ui.SetFont(ui.GetDefaultFont());
	}
}

void CTextWidget::BuildWrappedLines(
	CUIRenderer& ui,
	CFontHandle hFont,
	float32 fontSize) const
{
	float32 previousSpacing = ui.GetLetterSpacing();
	ui.SetLetterSpacing(m_LetterSpacing);
	m_WrappedLines.RemoveAll();
	m_WrappedLineHeight = ui.MeasureTextHeight(" ");
	if (m_WrappedLineHeight <= 0.0f)
	{
		m_WrappedLineHeight = fontSize;
	}

	m_hWrappedFont = hFont;
	m_WrappedFontSize = fontSize;
	m_WrappedMaxWidth = m_MaxWidth;
	m_WrappedText = m_Text;
	if (m_MaxWidth <= 0.0f)
	{
		ui.SetLetterSpacing(previousSpacing);

		return;
	}

	CFixedString line;
	const char* pCursor = m_Text.c_str();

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
			if (ui.MeasureTextWidth(candidate.c_str()) <= m_MaxWidth)
			{
				line = candidate.c_str();
				restLength = 0;
			}
			else if (!line.IsEmpty())
			{
				m_WrappedLines.AddToTail(line);
				line.Clear();
			}
			else
			{
				int32 fit = 1;
				while (fit < restLength)
				{
					CFixedString prefix;
					prefix.Assign(pRest, size_t(fit + 1));
					if (ui.MeasureTextWidth(prefix.c_str()) > m_MaxWidth)
					{
						break;
					}
					fit++;
				}

				CFixedString drawn;
				drawn.Assign(pRest, size_t(fit));
				m_WrappedLines.AddToTail(drawn);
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
		m_WrappedLines.AddToTail(line);
	}

	ui.SetLetterSpacing(previousSpacing);
}

UI_REGISTER_WIDGET(CTextWidget);
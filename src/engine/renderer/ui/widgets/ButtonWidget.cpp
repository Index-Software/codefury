//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/widgets/ButtonWidget.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/UILayoutData.h"
#include <string.h>

CButtonWidget::CButtonWidget() :
	m_FillColor(0.13f, 0.14f, 0.18f, 1.0f),
	m_FocusedFillColor(0.23f, 0.32f, 0.55f, 1.0f),
	m_HoveredFillColor(0.2f, 0.22f, 0.3f, 1.0f),
	m_PressedFillColor(0.3f, 0.45f, 0.7f, 1.0f),
	m_FocusedOutlineWidth(2.0f),
	m_IsPressed(false),
	m_WasActivated(false)
{
	SetFocusable(true);
	SetAlign(WidgetAlign_t::Center);
}

void CButtonWidget::SetFillColor(const CColor& color)
{
	m_FillColor = color;
}

CColor CButtonWidget::GetFillColor() const
{
	return m_FillColor;
}

void CButtonWidget::SetFocusedFillColor(const CColor& color)
{
	m_FocusedFillColor = color;
}

CColor CButtonWidget::GetFocusedFillColor() const
{
	return m_FocusedFillColor;
}

void CButtonWidget::SetHoveredFillColor(const CColor& color)
{
	m_HoveredFillColor = color;
}

CColor CButtonWidget::GetHoveredFillColor() const
{
	return m_HoveredFillColor;
}

void CButtonWidget::SetPressedFillColor(const CColor& color)
{
	m_PressedFillColor = color;
}

CColor CButtonWidget::GetPressedFillColor() const
{
	return m_PressedFillColor;
}

void CButtonWidget::SetFocusedOutlineWidth(float32 width)
{
	m_FocusedOutlineWidth = width;
}

float32 CButtonWidget::GetFocusedOutlineWidth() const
{
	return m_FocusedOutlineWidth;
}

bool CButtonWidget::WasActivated() const
{
	return m_WasActivated;
}

bool CButtonWidget::IsPressed() const
{
	return m_IsPressed;
}

bool CButtonWidget::ApplyUIProperty(
	const char* pName,
	const UIValue_t& value)
{
	if (strcmp(pName, "fillColor") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Color)
		{
			return false;
		}

		SetFillColor(CColor(
			value.m_Floats[0],
			value.m_Floats[1],
			value.m_Floats[2],
			value.m_Floats[3]));

		return true;
	}

	if (strcmp(pName, "focusedFillColor") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Color)
		{
			return false;
		}

		SetFocusedFillColor(CColor(
			value.m_Floats[0],
			value.m_Floats[1],
			value.m_Floats[2],
			value.m_Floats[3]));

		return true;
	}

	if (strcmp(pName, "hoveredFillColor") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Color)
		{
			return false;
		}

		SetHoveredFillColor(CColor(
			value.m_Floats[0],
			value.m_Floats[1],
			value.m_Floats[2],
			value.m_Floats[3]));

		return true;
	}

	if (strcmp(pName, "pressedFillColor") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Color)
		{
			return false;
		}

		SetPressedFillColor(CColor(
			value.m_Floats[0],
			value.m_Floats[1],
			value.m_Floats[2],
			value.m_Floats[3]));

		return true;
	}

	if (strcmp(pName, "focusedOutlineWidth") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Float)
		{
			return false;
		}

		SetFocusedOutlineWidth(value.m_Floats[0]);

		return true;
	}

	return CTextWidget::ApplyUIProperty(pName, value);
}

void CButtonWidget::Draw(CUIRenderer& ui) const
{
	CColor fillColor = m_FillColor;
	if (m_IsPressed)
	{
		fillColor = m_PressedFillColor;
	}
	else if (IsFocused())
	{
		fillColor = m_FocusedFillColor;
	}
	else if (IsHovered())
	{
		fillColor = m_HoveredFillColor;
	}

	ui.SetDrawColor(fillColor);
	ui.DrawFilledRect(
		int32(m_RectX),
		int32(m_RectY),
		int32(m_RectX + m_RectWidth),
		int32(m_RectY + m_RectHeight));
	if (IsFocused() && m_FocusedOutlineWidth > 0.0f)
	{
		DrawRectOutline(
			ui,
			m_RectX,
			m_RectY,
			m_RectWidth,
			m_RectHeight,
			CColor::White,
			m_FocusedOutlineWidth);
	}

	CTextWidget::Draw(ui);
}

UI_REGISTER_WIDGET(CButtonWidget);
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/widgets/FrameWidget.h"
#include "renderer/material/Material.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/UILayoutData.h"
#include <string.h>

CFrameWidget::CFrameWidget() :
	m_Color(0.0f, 0.0f, 0.0f, 0.0f),
	m_OutlineColor(0.0f, 0.0f, 0.0f, 1.0f),
	m_OutlineWidth(0.0f)
{
}

void CFrameWidget::SetColor(const CColor& color)
{
	m_Color = color;
}

CColor CFrameWidget::GetColor() const
{
	return m_Color;
}

void CFrameWidget::SetMaterial(CMaterial* pMaterial)
{
	m_pMaterial.Reset(pMaterial);
}

CRef<CMaterial> CFrameWidget::GetMaterial() const
{
	return CRef<CMaterial>(m_pMaterial.Get());
}

void CFrameWidget::SetOutlineColor(const CColor& color)
{
	m_OutlineColor = color;
}

CColor CFrameWidget::GetOutlineColor() const
{
	return m_OutlineColor;
}

void CFrameWidget::SetOutlineWidth(float32 width)
{
	m_OutlineWidth = width;
}

float32 CFrameWidget::GetOutlineWidth() const
{
	return m_OutlineWidth;
}

bool CFrameWidget::ApplyUIProperty(
	const char* pName,
	const UIValue_t& value)
{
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

	if (strcmp(pName, "material") == 0)
	{
		CRef<CMaterial> material;
		if (!ResolveUIMaterial(value, material))
		{
			return false;
		}

		SetMaterial(material.Get());

		return true;
	}

	return CWidget::ApplyUIProperty(pName, value);
}

void CFrameWidget::MeasureContent(
	CUIRenderer& ui,
	float32& outWidth,
	float32& outHeight) const
{
	float32 paddingWidth = m_PaddingLeft + m_PaddingRight;
	float32 paddingHeight = m_PaddingBottom + m_PaddingTop;
	if (m_LayoutMode == WidgetLayoutMode_t::Vertical)
	{
		float32 width = paddingWidth;
		float32 height = paddingHeight;
		int32 visibleCount = 0;
		for (int32 i = 0; i < m_Children.Count(); i++)
		{
			CWidget* pChild = m_Children.Get(i);
			if (!pChild || !pChild->GetVisible())
			{
				continue;
			}

			float32 childWidth = 0.0f;
			float32 childHeight = 0.0f;
			pChild->GetDesiredSize(ui, childWidth, childHeight);
			if (paddingWidth + childWidth > width)
			{
				width = paddingWidth + childWidth;
			}
			height += childHeight;
			visibleCount++;
		}

		if (visibleCount > 1)
		{
			height += m_Spacing * float32(visibleCount - 1);
		}

		outWidth = width;
		outHeight = height;
	}
	else if (m_LayoutMode == WidgetLayoutMode_t::Horizontal)
	{
		float32 width = paddingWidth;
		float32 height = paddingHeight;
		int32 visibleCount = 0;
		for (int32 i = 0; i < m_Children.Count(); i++)
		{
			CWidget* pChild = m_Children.Get(i);
			if (!pChild || !pChild->GetVisible())
			{
				continue;
			}

			float32 childWidth = 0.0f;
			float32 childHeight = 0.0f;
			pChild->GetDesiredSize(ui, childWidth, childHeight);
			width += childWidth;
			if (paddingHeight + childHeight > height)
			{
				height = paddingHeight + childHeight;
			}
			visibleCount++;
		}

		if (visibleCount > 1)
		{
			width += m_Spacing * float32(visibleCount - 1);
		}

		outWidth = width;
		outHeight = height;
	}
	else
	{
		float32 extentX = m_PaddingLeft;
		float32 extentY = m_PaddingBottom;
		for (int32 i = 0; i < m_Children.Count(); i++)
		{
			CWidget* pChild = m_Children.Get(i);
			if (!pChild || !pChild->GetVisible())
			{
				continue;
			}

			float32 childWidth = 0.0f;
			float32 childHeight = 0.0f;
			pChild->GetDesiredSize(ui, childWidth, childHeight);
			float32 childExtentX = pChild->GetOffsetMinX() + childWidth;
			float32 childExtentY = pChild->GetOffsetMinY() + childHeight;
			if (childExtentX > extentX)
			{
				extentX = childExtentX;
			}
			if (childExtentY > extentY)
			{
				extentY = childExtentY;
			}
		}

		outWidth = extentX + m_PaddingRight;
		outHeight = extentY + m_PaddingTop;
	}
}

void CFrameWidget::Draw(CUIRenderer& ui) const
{
	int32 x0 = int32(m_RectX);
	int32 y0 = int32(m_RectY);
	int32 x1 = int32(m_RectX + m_RectWidth);
	int32 y1 = int32(m_RectY + m_RectHeight);
	if (m_pMaterial.IsValid())
	{
		ui.SetDrawColor(m_Color);
		ui.DrawTexturedRect(m_pMaterial.Get(), x0, y0, x1, y1);
	}
	else if (m_Color.m_A > 0.0f)
	{
		ui.SetDrawColor(m_Color);
		ui.DrawFilledRect(x0, y0, x1, y1);
	}

	if (m_OutlineWidth > 0.0f)
	{
		DrawRectOutline(
			ui,
			m_RectX,
			m_RectY,
			m_RectWidth,
			m_RectHeight,
			m_OutlineColor,
			m_OutlineWidth);
	}
}

UI_REGISTER_WIDGET(CFrameWidget);
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/widgets/ImageWidget.h"
#include "renderer/material/Material.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/UILayoutData.h"
#include <string.h>

CImageWidget::CImageWidget() :
	m_TintColor(1.0f, 1.0f, 1.0f, 1.0f)
{
}

void CImageWidget::SetMaterial(CMaterial* pMaterial)
{
	m_pMaterial.Reset(pMaterial);
}

CRef<CMaterial> CImageWidget::GetMaterial() const
{
	return CRef<CMaterial>(m_pMaterial.Get());
}

void CImageWidget::SetTintColor(const CColor& color)
{
	m_TintColor = color;
}

CColor CImageWidget::GetTintColor() const
{
	return m_TintColor;
}

void CImageWidget::Draw(CUIRenderer& ui) const
{
	if (!m_pMaterial.IsValid())
	{
		return;
	}

	ui.SetDrawColor(m_TintColor);
	ui.DrawTexturedRect(
		m_pMaterial.Get(),
		int32(m_RectX),
		int32(m_RectY),
		int32(m_RectX + m_RectWidth),
		int32(m_RectY + m_RectHeight));
}

bool CImageWidget::ApplyUIProperty(
	const char* pName,
	const UIValue_t& value)
{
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

	if (strcmp(pName, "tintColor") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Color)
		{
			return false;
		}

		SetTintColor(CColor(
			value.m_Floats[0],
			value.m_Floats[1],
			value.m_Floats[2],
			value.m_Floats[3]));

		return true;
	}

	return CWidget::ApplyUIProperty(pName, value);
}

UI_REGISTER_WIDGET(CImageWidget);
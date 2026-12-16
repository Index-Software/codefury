//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef IMAGE_WIDGET_H
#define IMAGE_WIDGET_H

#pragma once

#include "renderer/ui/widgets/Widget.h"
#include "utils/Color.h"
#include "utils/RefCounted.h"

class CMaterial;

class CImageWidget : public CWidget
{
public:
	CImageWidget() WREN_CONSTRUCTOR("init new()");

	virtual const char* TypeName() const override
	{
		return "CImageWidget";
	}

	void SetMaterial(CMaterial* pMaterial) WREN_BIND("setMaterial(_)");
	CRef<CMaterial> GetMaterial() const WREN_BIND("getMaterial()");
	void SetTintColor(const CColor& color) WREN_BIND("setTintColor(_)");
	CColor GetTintColor() const WREN_BIND("getTintColor()");
	virtual bool ApplyUIProperty(
		const char* pName,
		const UIValue_t& value) override;
protected:
	virtual void Draw(CUIRenderer& ui) const override;
private:
	CColor m_TintColor;
	CRef<CMaterial> m_pMaterial;
};

#endif // IMAGE_WIDGET_H
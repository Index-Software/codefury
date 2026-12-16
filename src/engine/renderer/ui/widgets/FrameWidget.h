//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef FRAME_WIDGET_H
#define FRAME_WIDGET_H

#pragma once

#include "renderer/ui/widgets/Widget.h"
#include "utils/Color.h"
#include "utils/RefCounted.h"

class CMaterial;

class CFrameWidget : public CWidget
{
public:
	CFrameWidget() WREN_CONSTRUCTOR("init new()");

	virtual const char* TypeName() const override
	{
		return "CFrameWidget";
	}

	void SetColor(const CColor& color) WREN_BIND("setColor(_)");
	CColor GetColor() const WREN_BIND("getColor()");
	void SetMaterial(CMaterial* pMaterial) WREN_BIND("setMaterial(_)");
	CRef<CMaterial> GetMaterial() const WREN_BIND("getMaterial()");
	void SetOutlineColor(const CColor& color)
		WREN_BIND("setOutlineColor(_)");
	CColor GetOutlineColor() const WREN_BIND("getOutlineColor()");
	void SetOutlineWidth(float32 width) WREN_BIND("setOutlineWidth(_)");
	float32 GetOutlineWidth() const WREN_BIND("getOutlineWidth()");
	virtual bool ApplyUIProperty(
		const char* pName,
		const UIValue_t& value) override;
protected:
	virtual void MeasureContent(
		CUIRenderer& ui,
		float32& outWidth,
		float32& outHeight) const override;
	virtual void Draw(CUIRenderer& ui) const override;
private:
	CColor m_Color;
	CColor m_OutlineColor;
	CRef<CMaterial> m_pMaterial;
	float32 m_OutlineWidth;
};

#endif // FRAME_WIDGET_H
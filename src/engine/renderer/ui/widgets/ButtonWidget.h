//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef BUTTON_WIDGET_H
#define BUTTON_WIDGET_H

#pragma once

#include "renderer/ui/widgets/TextWidget.h"
#include "utils/Color.h"

class CButtonWidget : public CTextWidget
{
public:
	CButtonWidget() WREN_CONSTRUCTOR("init new()");

	virtual const char* TypeName() const override
	{
		return "CButtonWidget";
	}

	void SetFillColor(const CColor& color) WREN_BIND("setFillColor(_)");
	CColor GetFillColor() const WREN_BIND("getFillColor()");
	void SetFocusedFillColor(const CColor& color)
		WREN_BIND("setFocusedFillColor(_)");
	CColor GetFocusedFillColor() const WREN_BIND("getFocusedFillColor()");
	void SetHoveredFillColor(const CColor& color)
		WREN_BIND("setHoveredFillColor(_)");
	CColor GetHoveredFillColor() const WREN_BIND("getHoveredFillColor()");
	void SetPressedFillColor(const CColor& color)
		WREN_BIND("setPressedFillColor(_)");
	CColor GetPressedFillColor() const WREN_BIND("getPressedFillColor()");
	void SetFocusedOutlineWidth(float32 width)
		WREN_BIND("setFocusedOutlineWidth(_)");
	float32 GetFocusedOutlineWidth() const
		WREN_BIND("getFocusedOutlineWidth()");
	bool WasActivated() const WREN_BIND("wasActivated()");
	bool IsPressed() const WREN_BIND("isPressed()");
	virtual bool ApplyUIProperty(
		const char* pName,
		const UIValue_t& value) override;
protected:
	virtual void Draw(CUIRenderer& ui) const override;
	void SetPressedState(bool isPressed)
	{
		m_IsPressed = isPressed;
	}

	void SetWasActivatedState(bool wasActivated)
	{
		m_WasActivated = wasActivated;
	}

	friend class CUIManager;
private:
	CColor m_FillColor;
	CColor m_FocusedFillColor;
	CColor m_HoveredFillColor;
	CColor m_PressedFillColor;
	float32 m_FocusedOutlineWidth;
	bool m_IsPressed;
	bool m_WasActivated;
};

#endif // BUTTON_WIDGET_H
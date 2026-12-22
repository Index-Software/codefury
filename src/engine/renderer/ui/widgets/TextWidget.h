//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TEXT_WIDGET_H
#define TEXT_WIDGET_H

#pragma once

#include "renderer/ui/widgets/Widget.h"
#include "renderer/text/Font.h"
#include "utils/Color.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"

class CTextWidget : public CWidget
{
public:
	CTextWidget() WREN_CONSTRUCTOR("init new()");

	virtual const char* TypeName() const override
	{
		return "CTextWidget";
	}

	void SetText(const char* pText) WREN_BIND("setText(_)")
	WREN_BIND("CButtonWidget:setText(_)");
	const char* GetText() const WREN_BIND("getText()")
	WREN_BIND("CButtonWidget:getText()");
	void SetFont(CFontHandle hFont) WREN_BIND("setFont(_)")
	WREN_BIND("CButtonWidget:setFont(_)");
	CFontHandle GetFont() const WREN_BIND("getFont()")
	WREN_BIND("CButtonWidget:getFont()");
	void SetFontSize(float32 size) WREN_BIND("setFontSize(_)")
	WREN_BIND("CButtonWidget:setFontSize(_)");
	float32 GetFontSize() const WREN_BIND("getFontSize()")
	WREN_BIND("CButtonWidget:getFontSize()");
	void SetColor(const CColor& color) WREN_BIND("setColor(_)")
	WREN_BIND("CButtonWidget:setColor(_)");
	CColor GetColor() const WREN_BIND("getColor()")
	WREN_BIND("CButtonWidget:getColor()");
	void SetAlign(WidgetAlign_t::Enum align) WREN_BIND("setAlign(_)")
	WREN_BIND("CButtonWidget:setAlign(_)");
	WidgetAlign_t::Enum GetAlign() const WREN_BIND("getAlign()")
	WREN_BIND("CButtonWidget:getAlign()");
	void SetOutlineColor(const CColor& color)
		WREN_BIND("setOutlineColor(_)")
	WREN_BIND("CButtonWidget:setOutlineColor(_)");
	CColor GetOutlineColor() const WREN_BIND("getOutlineColor()")
	WREN_BIND("CButtonWidget:getOutlineColor()");
	void SetOutlineWidth(float32 width) WREN_BIND("setOutlineWidth(_)")
	WREN_BIND("CButtonWidget:setOutlineWidth(_)");
	float32 GetOutlineWidth() const WREN_BIND("getOutlineWidth()")
	WREN_BIND("CButtonWidget:getOutlineWidth()");
	void SetLetterSpacing(float32 spacing) WREN_BIND("setLetterSpacing(_)")
	WREN_BIND("CButtonWidget:setLetterSpacing(_)");
	float32 GetLetterSpacing() const WREN_BIND("getLetterSpacing()")
	WREN_BIND("CButtonWidget:getLetterSpacing()");
	void SetMaxWidth(float32 width) WREN_BIND("setMaxWidth(_)")
	WREN_BIND("CButtonWidget:setMaxWidth(_)");
	float32 GetMaxWidth() const WREN_BIND("getMaxWidth()")
	WREN_BIND("CButtonWidget:getMaxWidth()");
	virtual bool ApplyUIProperty(
		const char* pName,
		const UIValue_t& value) override;
	virtual bool ResolveFontName(CUIRenderer& ui) override;
protected:
	virtual void MeasureContent(
		CUIRenderer& ui,
		float32& outWidth,
		float32& outHeight) const override;
	virtual void Draw(CUIRenderer& ui) const override;
private:
	void BuildWrappedLines(
		CUIRenderer& ui,
		CFontHandle hFont,
		float32 fontSize) const;

	CFixedString m_Text;
	CFixedString m_FontName;
	CColor m_Color;
	CColor m_OutlineColor;
	float32 m_FontSize;
	float32 m_OutlineWidth;
	float32 m_LetterSpacing;
	float32 m_MaxWidth;
	CFontHandle m_hFont;
	WidgetAlign_t::Enum m_Align;
	mutable CUtlVector<CFixedString> m_WrappedLines;
	mutable float32 m_WrappedLineHeight;
	mutable CFontHandle m_hWrappedFont;
	mutable float32 m_WrappedFontSize;
	mutable float32 m_WrappedMaxWidth;
	mutable CFixedString m_WrappedText;
};

#endif // TEXT_WIDGET_H
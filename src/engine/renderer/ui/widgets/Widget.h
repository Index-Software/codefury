//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef WIDGET_H
#define WIDGET_H

#pragma once

#include "mathsfury/Vector3.h"
#include "utils/Color.h"
#include "utils/FixedString.h"
#include "utils/RefCounted.h"
#include "WrenBind.h"

class CEntity;
class CEntityRegistry;
class CMaterial;
class CUIRenderer;
class CUIManager;

struct UIValue_t;

struct WidgetLayoutMode_t
{
	enum Enum
	{
		None,
		Vertical,
		Horizontal,
		Count
	};
};

struct WidgetSizeMode_t
{
	enum Enum
	{
		Reference,
		ExactPixels,
		FitContent,
		Count
	};
};

struct WidgetAlign_t
{
	enum Enum
	{
		Left,
		Center,
		Right,
		Count
	};
};

struct WidgetRect_t
{
	float32 m_X;
	float32 m_Y;
	float32 m_Width;
	float32 m_Height;
};

class CWidget : public CRefCounted
{
public:
	CWidget() WREN_CONSTRUCTOR("init new()");
	virtual ~CWidget() override;

	virtual const char* TypeName() const
	{
		return "CWidget";
	}

	virtual bool IsType(const char* pTypeName) const;

	void AddChild(CWidget* pChild) WREN_BIND("addChild(_)")
	WREN_BIND("CFrameWidget:addChild(_)")
	WREN_BIND("CTextWidget:addChild(_)")
	WREN_BIND("CButtonWidget:addChild(_)")
	WREN_BIND("CImageWidget:addChild(_)");
	void RemoveChild(CWidget* pChild) WREN_BIND("removeChild(_)")
	WREN_BIND("CFrameWidget:removeChild(_)")
	WREN_BIND("CTextWidget:removeChild(_)")
	WREN_BIND("CButtonWidget:removeChild(_)")
	WREN_BIND("CImageWidget:removeChild(_)");
	void RemoveFromParent() WREN_BIND("removeFromParent()")
	WREN_BIND("CFrameWidget:removeFromParent()")
	WREN_BIND("CTextWidget:removeFromParent()")
	WREN_BIND("CButtonWidget:removeFromParent()")
	WREN_BIND("CImageWidget:removeFromParent()");
	int32 GetChildCount() const WREN_BIND("getChildCount()")
	WREN_BIND("CFrameWidget:getChildCount()")
	WREN_BIND("CTextWidget:getChildCount()")
	WREN_BIND("CButtonWidget:getChildCount()")
	WREN_BIND("CImageWidget:getChildCount()");
	CRef<CWidget> GetChild(int32 index) WREN_BIND("getChild(_)")
	WREN_BIND("CFrameWidget:getChild(_)")
	WREN_BIND("CTextWidget:getChild(_)")
	WREN_BIND("CButtonWidget:getChild(_)")
	WREN_BIND("CImageWidget:getChild(_)");
	CRef<CWidget> GetParent() const WREN_BIND("getParent()")
	WREN_BIND("CFrameWidget:getParent()")
	WREN_BIND("CTextWidget:getParent()")
	WREN_BIND("CButtonWidget:getParent()")
	WREN_BIND("CImageWidget:getParent()");
	CRef<CWidget> FindByName(const char* pName)
		WREN_BIND("findByName(_)")
	WREN_BIND("CFrameWidget:findByName(_)")
	WREN_BIND("CTextWidget:findByName(_)")
	WREN_BIND("CButtonWidget:findByName(_)")
	WREN_BIND("CImageWidget:findByName(_)");
	void SetName(const char* pName);
	const char* GetName() const;
	bool IsModal() const
	{
		return m_IsModal;
	}

	void SetModal(bool isModal)
	{
		m_IsModal = isModal;
	}

	void SetVisible(bool isVisible) WREN_BIND("setVisible(_)")
	WREN_BIND("CFrameWidget:setVisible(_)")
	WREN_BIND("CTextWidget:setVisible(_)")
	WREN_BIND("CButtonWidget:setVisible(_)")
	WREN_BIND("CImageWidget:setVisible(_)");
	bool GetVisible() const WREN_BIND("getVisible()")
	WREN_BIND("CFrameWidget:getVisible()")
	WREN_BIND("CTextWidget:getVisible()")
	WREN_BIND("CButtonWidget:getVisible()")
	WREN_BIND("CImageWidget:getVisible()");
	void SetEnabled(bool isEnabled) WREN_BIND("setEnabled(_)")
	WREN_BIND("CFrameWidget:setEnabled(_)")
	WREN_BIND("CTextWidget:setEnabled(_)")
	WREN_BIND("CButtonWidget:setEnabled(_)")
	WREN_BIND("CImageWidget:setEnabled(_)");
	bool GetEnabled() const WREN_BIND("getEnabled()")
	WREN_BIND("CFrameWidget:getEnabled()")
	WREN_BIND("CTextWidget:getEnabled()")
	WREN_BIND("CButtonWidget:getEnabled()")
	WREN_BIND("CImageWidget:getEnabled()");
	void SetFocusable(bool isFocusable) WREN_BIND("setFocusable(_)")
	WREN_BIND("CFrameWidget:setFocusable(_)")
	WREN_BIND("CTextWidget:setFocusable(_)")
	WREN_BIND("CButtonWidget:setFocusable(_)")
	WREN_BIND("CImageWidget:setFocusable(_)");
	bool IsFocusable() const WREN_BIND("isFocusable()")
	WREN_BIND("CFrameWidget:isFocusable()")
	WREN_BIND("CTextWidget:isFocusable()")
	WREN_BIND("CButtonWidget:isFocusable()")
	WREN_BIND("CImageWidget:isFocusable()");
	void SetIgnorePointer(bool ignore) WREN_BIND("setIgnorePointer(_)")
	WREN_BIND("CFrameWidget:setIgnorePointer(_)")
	WREN_BIND("CTextWidget:setIgnorePointer(_)")
	WREN_BIND("CButtonWidget:setIgnorePointer(_)")
	WREN_BIND("CImageWidget:setIgnorePointer(_)");
	bool IsIgnorePointer() const WREN_BIND("isIgnorePointer()")
	WREN_BIND("CFrameWidget:isIgnorePointer()")
	WREN_BIND("CTextWidget:isIgnorePointer()")
	WREN_BIND("CButtonWidget:isIgnorePointer()")
	WREN_BIND("CImageWidget:isIgnorePointer()");
	void SetClipChildren(bool clip) WREN_BIND("setClipChildren(_)")
	WREN_BIND("CFrameWidget:setClipChildren(_)")
	WREN_BIND("CTextWidget:setClipChildren(_)")
	WREN_BIND("CButtonWidget:setClipChildren(_)")
	WREN_BIND("CImageWidget:setClipChildren(_)");
	bool IsClipChildren() const WREN_BIND("isClipChildren()")
	WREN_BIND("CFrameWidget:isClipChildren()")
	WREN_BIND("CTextWidget:isClipChildren()")
	WREN_BIND("CButtonWidget:isClipChildren()")
	WREN_BIND("CImageWidget:isClipChildren()");
	void SetUseSafeArea(bool useSafeArea) WREN_BIND("setUseSafeArea(_)")
	WREN_BIND("CFrameWidget:setUseSafeArea(_)")
	WREN_BIND("CTextWidget:setUseSafeArea(_)")
	WREN_BIND("CButtonWidget:setUseSafeArea(_)")
	WREN_BIND("CImageWidget:setUseSafeArea(_)");
	bool IsUseSafeArea() const WREN_BIND("isUseSafeArea()")
	WREN_BIND("CFrameWidget:isUseSafeArea()")
	WREN_BIND("CTextWidget:isUseSafeArea()")
	WREN_BIND("CButtonWidget:isUseSafeArea()")
	WREN_BIND("CImageWidget:isUseSafeArea()");

	void SetAnchorMin(float32 x, float32 y) WREN_BIND("setAnchorMin(_,_)")
	WREN_BIND("CFrameWidget:setAnchorMin(_,_)")
	WREN_BIND("CTextWidget:setAnchorMin(_,_)")
	WREN_BIND("CButtonWidget:setAnchorMin(_,_)")
	WREN_BIND("CImageWidget:setAnchorMin(_,_)");
	float32 GetAnchorMinX() const WREN_BIND("getAnchorMinX()")
	WREN_BIND("CFrameWidget:getAnchorMinX()")
	WREN_BIND("CTextWidget:getAnchorMinX()")
	WREN_BIND("CButtonWidget:getAnchorMinX()")
	WREN_BIND("CImageWidget:getAnchorMinX()");
	float32 GetAnchorMinY() const WREN_BIND("getAnchorMinY()")
	WREN_BIND("CFrameWidget:getAnchorMinY()")
	WREN_BIND("CTextWidget:getAnchorMinY()")
	WREN_BIND("CButtonWidget:getAnchorMinY()")
	WREN_BIND("CImageWidget:getAnchorMinY()");
	void SetAnchorMax(float32 x, float32 y) WREN_BIND("setAnchorMax(_,_)")
	WREN_BIND("CFrameWidget:setAnchorMax(_,_)")
	WREN_BIND("CTextWidget:setAnchorMax(_,_)")
	WREN_BIND("CButtonWidget:setAnchorMax(_,_)")
	WREN_BIND("CImageWidget:setAnchorMax(_,_)");
	float32 GetAnchorMaxX() const WREN_BIND("getAnchorMaxX()")
	WREN_BIND("CFrameWidget:getAnchorMaxX()")
	WREN_BIND("CTextWidget:getAnchorMaxX()")
	WREN_BIND("CButtonWidget:getAnchorMaxX()")
	WREN_BIND("CImageWidget:getAnchorMaxX()");
	float32 GetAnchorMaxY() const WREN_BIND("getAnchorMaxY()")
	WREN_BIND("CFrameWidget:getAnchorMaxY()")
	WREN_BIND("CTextWidget:getAnchorMaxY()")
	WREN_BIND("CButtonWidget:getAnchorMaxY()")
	WREN_BIND("CImageWidget:getAnchorMaxY()");
	void SetPivot(float32 x, float32 y) WREN_BIND("setPivot(_,_)")
	WREN_BIND("CFrameWidget:setPivot(_,_)")
	WREN_BIND("CTextWidget:setPivot(_,_)")
	WREN_BIND("CButtonWidget:setPivot(_,_)")
	WREN_BIND("CImageWidget:setPivot(_,_)");
	float32 GetPivotX() const WREN_BIND("getPivotX()")
	WREN_BIND("CFrameWidget:getPivotX()")
	WREN_BIND("CTextWidget:getPivotX()")
	WREN_BIND("CButtonWidget:getPivotX()")
	WREN_BIND("CImageWidget:getPivotX()");
	float32 GetPivotY() const WREN_BIND("getPivotY()")
	WREN_BIND("CFrameWidget:getPivotY()")
	WREN_BIND("CTextWidget:getPivotY()")
	WREN_BIND("CButtonWidget:getPivotY()")
	WREN_BIND("CImageWidget:getPivotY()");
	void SetSize(float32 width, float32 height) WREN_BIND("setSize(_,_)")
	WREN_BIND("CFrameWidget:setSize(_,_)")
	WREN_BIND("CTextWidget:setSize(_,_)")
	WREN_BIND("CButtonWidget:setSize(_,_)")
	WREN_BIND("CImageWidget:setSize(_,_)");
	float32 GetSizeX() const WREN_BIND("getSizeX()")
	WREN_BIND("CFrameWidget:getSizeX()")
	WREN_BIND("CTextWidget:getSizeX()")
	WREN_BIND("CButtonWidget:getSizeX()")
	WREN_BIND("CImageWidget:getSizeX()");
	float32 GetSizeY() const WREN_BIND("getSizeY()")
	WREN_BIND("CFrameWidget:getSizeY()")
	WREN_BIND("CTextWidget:getSizeY()")
	WREN_BIND("CButtonWidget:getSizeY()")
	WREN_BIND("CImageWidget:getSizeY()");
	void SetSizeMode(WidgetSizeMode_t::Enum mode)
		WREN_BIND("setSizeMode(_)")
	WREN_BIND("CFrameWidget:setSizeMode(_)")
	WREN_BIND("CTextWidget:setSizeMode(_)")
	WREN_BIND("CButtonWidget:setSizeMode(_)")
	WREN_BIND("CImageWidget:setSizeMode(_)");
	WidgetSizeMode_t::Enum GetSizeMode() const WREN_BIND("getSizeMode()")
	WREN_BIND("CFrameWidget:getSizeMode()")
	WREN_BIND("CTextWidget:getSizeMode()")
	WREN_BIND("CButtonWidget:getSizeMode()")
	WREN_BIND("CImageWidget:getSizeMode()");
	void SetOffsetMin(float32 x, float32 y) WREN_BIND("setOffsetMin(_,_)")
	WREN_BIND("CFrameWidget:setOffsetMin(_,_)")
	WREN_BIND("CTextWidget:setOffsetMin(_,_)")
	WREN_BIND("CButtonWidget:setOffsetMin(_,_)")
	WREN_BIND("CImageWidget:setOffsetMin(_,_)");
	float32 GetOffsetMinX() const WREN_BIND("getOffsetMinX()")
	WREN_BIND("CFrameWidget:getOffsetMinX()")
	WREN_BIND("CTextWidget:getOffsetMinX()")
	WREN_BIND("CButtonWidget:getOffsetMinX()")
	WREN_BIND("CImageWidget:getOffsetMinX()");
	float32 GetOffsetMinY() const WREN_BIND("getOffsetMinY()")
	WREN_BIND("CFrameWidget:getOffsetMinY()")
	WREN_BIND("CTextWidget:getOffsetMinY()")
	WREN_BIND("CButtonWidget:getOffsetMinY()")
	WREN_BIND("CImageWidget:getOffsetMinY()");
	void SetOffsetMax(float32 x, float32 y) WREN_BIND("setOffsetMax(_,_)")
	WREN_BIND("CFrameWidget:setOffsetMax(_,_)")
	WREN_BIND("CTextWidget:setOffsetMax(_,_)")
	WREN_BIND("CButtonWidget:setOffsetMax(_,_)")
	WREN_BIND("CImageWidget:setOffsetMax(_,_)");
	float32 GetOffsetMaxX() const WREN_BIND("getOffsetMaxX()")
	WREN_BIND("CFrameWidget:getOffsetMaxX()")
	WREN_BIND("CTextWidget:getOffsetMaxX()")
	WREN_BIND("CButtonWidget:getOffsetMaxX()")
	WREN_BIND("CImageWidget:getOffsetMaxX()");
	float32 GetOffsetMaxY() const WREN_BIND("getOffsetMaxY()")
	WREN_BIND("CFrameWidget:getOffsetMaxY()")
	WREN_BIND("CTextWidget:getOffsetMaxY()")
	WREN_BIND("CButtonWidget:getOffsetMaxY()")
	WREN_BIND("CImageWidget:getOffsetMaxY()");

	float32 GetRectX() const WREN_BIND("getRectX()")
	WREN_BIND("CFrameWidget:getRectX()")
	WREN_BIND("CTextWidget:getRectX()")
	WREN_BIND("CButtonWidget:getRectX()")
	WREN_BIND("CImageWidget:getRectX()");
	float32 GetRectY() const WREN_BIND("getRectY()")
	WREN_BIND("CFrameWidget:getRectY()")
	WREN_BIND("CTextWidget:getRectY()")
	WREN_BIND("CButtonWidget:getRectY()")
	WREN_BIND("CImageWidget:getRectY()");
	float32 GetRectWidth() const WREN_BIND("getRectWidth()")
	WREN_BIND("CFrameWidget:getRectWidth()")
	WREN_BIND("CTextWidget:getRectWidth()")
	WREN_BIND("CButtonWidget:getRectWidth()")
	WREN_BIND("CImageWidget:getRectWidth()");
	float32 GetRectHeight() const WREN_BIND("getRectHeight()")
	WREN_BIND("CFrameWidget:getRectHeight()")
	WREN_BIND("CTextWidget:getRectHeight()")
	WREN_BIND("CButtonWidget:getRectHeight()")
	WREN_BIND("CImageWidget:getRectHeight()");

	void SetLayoutMode(WidgetLayoutMode_t::Enum mode)
		WREN_BIND("setLayoutMode(_)")
	WREN_BIND("CFrameWidget:setLayoutMode(_)")
	WREN_BIND("CTextWidget:setLayoutMode(_)")
	WREN_BIND("CButtonWidget:setLayoutMode(_)")
	WREN_BIND("CImageWidget:setLayoutMode(_)");
	WidgetLayoutMode_t::Enum GetLayoutMode() const
		WREN_BIND("getLayoutMode()")
	WREN_BIND("CFrameWidget:getLayoutMode()")
	WREN_BIND("CTextWidget:getLayoutMode()")
	WREN_BIND("CButtonWidget:getLayoutMode()")
	WREN_BIND("CImageWidget:getLayoutMode()");
	void SetPadding(
		float32 left,
		float32 bottom,
		float32 right,
		float32 top) WREN_BIND("setPadding(_,_,_,_)")
	WREN_BIND("CFrameWidget:setPadding(_,_,_,_)")
	WREN_BIND("CTextWidget:setPadding(_,_,_,_)")
	WREN_BIND("CButtonWidget:setPadding(_,_,_,_)")
	WREN_BIND("CImageWidget:setPadding(_,_,_,_)");
	float32 GetPaddingLeft() const WREN_BIND("getPaddingLeft()")
	WREN_BIND("CFrameWidget:getPaddingLeft()")
	WREN_BIND("CTextWidget:getPaddingLeft()")
	WREN_BIND("CButtonWidget:getPaddingLeft()")
	WREN_BIND("CImageWidget:getPaddingLeft()");
	float32 GetPaddingBottom() const WREN_BIND("getPaddingBottom()")
	WREN_BIND("CFrameWidget:getPaddingBottom()")
	WREN_BIND("CTextWidget:getPaddingBottom()")
	WREN_BIND("CButtonWidget:getPaddingBottom()")
	WREN_BIND("CImageWidget:getPaddingBottom()");
	float32 GetPaddingRight() const WREN_BIND("getPaddingRight()")
	WREN_BIND("CFrameWidget:getPaddingRight()")
	WREN_BIND("CTextWidget:getPaddingRight()")
	WREN_BIND("CButtonWidget:getPaddingRight()")
	WREN_BIND("CImageWidget:getPaddingRight()");
	float32 GetPaddingTop() const WREN_BIND("getPaddingTop()")
	WREN_BIND("CFrameWidget:getPaddingTop()")
	WREN_BIND("CTextWidget:getPaddingTop()")
	WREN_BIND("CButtonWidget:getPaddingTop()")
	WREN_BIND("CImageWidget:getPaddingTop()");
	void SetSpacing(float32 spacing) WREN_BIND("setSpacing(_)")
	WREN_BIND("CFrameWidget:setSpacing(_)")
	WREN_BIND("CTextWidget:setSpacing(_)")
	WREN_BIND("CButtonWidget:setSpacing(_)")
	WREN_BIND("CImageWidget:setSpacing(_)");
	float32 GetSpacing() const WREN_BIND("getSpacing()")
	WREN_BIND("CFrameWidget:getSpacing()")
	WREN_BIND("CTextWidget:getSpacing()")
	WREN_BIND("CButtonWidget:getSpacing()")
	WREN_BIND("CImageWidget:getSpacing()");
	void SetLayoutAlign(WidgetAlign_t::Enum align)
		WREN_BIND("setLayoutAlign(_)")
	WREN_BIND("CFrameWidget:setLayoutAlign(_)")
	WREN_BIND("CTextWidget:setLayoutAlign(_)")
	WREN_BIND("CButtonWidget:setLayoutAlign(_)")
	WREN_BIND("CImageWidget:setLayoutAlign(_)");
	WidgetAlign_t::Enum GetLayoutAlign() const
		WREN_BIND("getLayoutAlign()")
	WREN_BIND("CFrameWidget:getLayoutAlign()")
	WREN_BIND("CTextWidget:getLayoutAlign()")
	WREN_BIND("CButtonWidget:getLayoutAlign()")
	WREN_BIND("CImageWidget:getLayoutAlign()");
	bool IsFocused() const WREN_BIND("isFocused()")
	WREN_BIND("CFrameWidget:isFocused()")
	WREN_BIND("CTextWidget:isFocused()")
	WREN_BIND("CButtonWidget:isFocused()")
	WREN_BIND("CImageWidget:isFocused()");
	bool IsHovered() const WREN_BIND("isHovered()")
	WREN_BIND("CFrameWidget:isHovered()")
	WREN_BIND("CTextWidget:isHovered()")
	WREN_BIND("CButtonWidget:isHovered()")
	WREN_BIND("CImageWidget:isHovered()");
	void SetWorldAnchor(CEntity entity, const CVector3& offset)
		WREN_BIND("setWorldAnchor(_,_)")
		WREN_BIND("CFrameWidget:setWorldAnchor(_,_)")
		WREN_BIND("CTextWidget:setWorldAnchor(_,_)")
		WREN_BIND("CButtonWidget:setWorldAnchor(_,_)")
		WREN_BIND("CImageWidget:setWorldAnchor(_,_)");
	void SetWorldAnchorOffset(const CVector3& offset)
		WREN_BIND("setWorldAnchorOffset(_)")
		WREN_BIND("CFrameWidget:setWorldAnchorOffset(_)")
		WREN_BIND("CTextWidget:setWorldAnchorOffset(_)")
		WREN_BIND("CButtonWidget:setWorldAnchorOffset(_)")
		WREN_BIND("CImageWidget:setWorldAnchorOffset(_)");
	void ClearWorldAnchor()
		WREN_BIND("clearWorldAnchor()")
		WREN_BIND("CFrameWidget:clearWorldAnchor()")
		WREN_BIND("CTextWidget:clearWorldAnchor()")
		WREN_BIND("CButtonWidget:clearWorldAnchor()")
		WREN_BIND("CImageWidget:clearWorldAnchor()");
	bool IsWorldAnchored() const
		WREN_BIND("isWorldAnchored()")
		WREN_BIND("CFrameWidget:isWorldAnchored()")
		WREN_BIND("CTextWidget:isWorldAnchored()")
		WREN_BIND("CButtonWidget:isWorldAnchored()")
		WREN_BIND("CImageWidget:isWorldAnchored()");
	CEntity GetWorldAnchorEntity() const
		WREN_BIND("getWorldAnchorEntity()")
		WREN_BIND("CFrameWidget:getWorldAnchorEntity()")
		WREN_BIND("CTextWidget:getWorldAnchorEntity()")
		WREN_BIND("CButtonWidget:getWorldAnchorEntity()")
		WREN_BIND("CImageWidget:getWorldAnchorEntity()");
	CVector3 GetWorldAnchorOffset() const
		WREN_BIND("getWorldAnchorOffset()")
		WREN_BIND("CFrameWidget:getWorldAnchorOffset()")
		WREN_BIND("CTextWidget:getWorldAnchorOffset()")
		WREN_BIND("CButtonWidget:getWorldAnchorOffset()")
		WREN_BIND("CImageWidget:getWorldAnchorOffset()");
	void SetWorldHeight(float32 height)
		WREN_BIND("setWorldHeight(_)")
		WREN_BIND("CFrameWidget:setWorldHeight(_)")
		WREN_BIND("CTextWidget:setWorldHeight(_)")
		WREN_BIND("CButtonWidget:setWorldHeight(_)")
		WREN_BIND("CImageWidget:setWorldHeight(_)");
	float32 GetWorldHeight() const
		WREN_BIND("getWorldHeight()")
		WREN_BIND("CFrameWidget:getWorldHeight()")
		WREN_BIND("CTextWidget:getWorldHeight()")
		WREN_BIND("CButtonWidget:getWorldHeight()")
		WREN_BIND("CImageWidget:getWorldHeight()");

	virtual bool ApplyUIProperty(
		const char* pName,
		const UIValue_t& value);
	virtual bool ResolveFontName(CUIRenderer& ui);
	void GetDesiredSize(
		CUIRenderer& ui,
		float32& outWidth,
		float32& outHeight) const;
	bool IsLayoutDirty() const
	{
		return m_IsLayoutDirty;
	}

	friend class CUIManager;
protected:
	virtual void MeasureContent(
		CUIRenderer& ui,
		float32& outWidth,
		float32& outHeight) const;
	virtual void Draw(CUIRenderer& ui) const;

	void SetLayoutDirty();

	bool ResolveUIMaterial(
		const UIValue_t& value,
		CRef<CMaterial>& outMaterial);
	static void DrawRectOutline(
		CUIRenderer& ui,
		float32 x,
		float32 y,
		float32 width,
		float32 height,
		const CColor& color,
		float32 thickness);

	void SetFocusedState(bool isFocused)
	{
		m_IsFocused = isFocused;
	}

	void SetHoveredState(bool isHovered)
	{
		m_IsHovered = isHovered;
	}

	CRefList<CWidget> m_Children;
	CWidget* m_pParent;
	CFixedString m_Name;
	float32 m_AnchorMinX;
	float32 m_AnchorMinY;
	float32 m_AnchorMaxX;
	float32 m_AnchorMaxY;
	float32 m_OffsetMinX;
	float32 m_OffsetMinY;
	float32 m_OffsetMaxX;
	float32 m_OffsetMaxY;
	float32 m_PivotX;
	float32 m_PivotY;
	float32 m_SizeWidth;
	float32 m_SizeHeight;
	float32 m_PaddingLeft;
	float32 m_PaddingBottom;
	float32 m_PaddingRight;
	float32 m_PaddingTop;
	float32 m_Spacing;
	float32 m_RectX;
	float32 m_RectY;
	float32 m_RectWidth;
	float32 m_RectHeight;
	WidgetSizeMode_t::Enum m_SizeMode;
	WidgetLayoutMode_t::Enum m_LayoutMode;
	WidgetAlign_t::Enum m_LayoutAlign;
	bool m_IsVisible;
	bool m_IsEnabled;
	bool m_IsFocusable;
	bool m_IsIgnorePointer;
	bool m_IsClipChildren;
	bool m_IsUseSafeArea;
	bool m_IsFocused;
	bool m_IsHovered;
	bool m_IsLayoutDirty;
	bool m_IsModal;
	CFixedString m_WorldAnchorName;
	CEntityRegistry* m_pWorldAnchorRegistry;
	CVector3 m_WorldAnchorOffset;
	uint32 m_WorldAnchorEntityID;
	float32 m_WorldHeight;
};

typedef CRef<CWidget> (*UIWidgetFactory_t)();

class CUIWidgetRegistry
{
public:
	static void Register(
		const char* pTypeName,
		UIWidgetFactory_t pFactory);
	static CRef<CWidget> Create(const char* pTypeName);
};

template<typename T>
CRef<CWidget> CreateUIWidget()
{
	CRef<T> widget = CRef<T>::Create();
	if (!widget.IsValid())
	{
		return CRef<CWidget>();
	}

	return CRef<CWidget>(widget.Get());
}

template<typename T>
class CUIWidgetRegistrar
{
public:
	CUIWidgetRegistrar(const char* pTypeName)
	{
		CUIWidgetRegistry::Register(pTypeName, &CreateUIWidget<T>);
	}
};

#define UI_REGISTER_WIDGET(Class) \
	static const CUIWidgetRegistrar<Class> s_##Class##Registration(#Class)

#endif // WIDGET_H
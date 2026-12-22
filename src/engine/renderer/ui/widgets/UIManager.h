//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef UI_MANAGER_H
#define UI_MANAGER_H

#pragma once

#include "renderer/text/Font.h"
#include "renderer/ui/widgets/Widget.h"
#include "utils/RefCounted.h"
#include "WrenBind.h"

class CButtonWidget;
class CUIRenderer;
class IInput;

struct ReferenceMode_t
{
	enum Enum
	{
		Auto,
		Explicit,
		Exact
	};
};

struct FocusDirection_t
{
	enum Enum
	{
		Up,
		Down,
		Left,
		Right
	};
};

class CUIManager : public CWrenBindSingleton<CUIManager>
{
	WREN_SINGLETON_DECL()
public:
	CUIManager();
	~CUIManager();

	bool Init(CUIRenderer& renderer);
	void Shutdown();
	void Update(IInput& input);
	void Draw();
	void DrawWorldAnchored();
	void BeginUIFrame(CUIRenderer& renderer);
	void EndUIFrame(CUIRenderer& renderer);
	float32 GetScale() const
	{
		return m_Scale;
	}

	float32 GetOffsetX() const
	{
		return m_OffsetX;
	}

	float32 GetOffsetY() const
	{
		return m_OffsetY;
	}

	float32 GetSpaceWidth() const
	{
		return m_Width;
	}

	float32 GetSpaceHeight() const
	{
		return m_Height;
	}

	void ShowLayout(CWidget* pRoot)
		WREN_BIND_SINGLETON("showLayout(_)", s_pUI);
	void ShowModalLayout(CWidget* pRoot)
		WREN_BIND_SINGLETON("showModalLayout(_)", s_pUI);
	void HideLayout(CWidget* pRoot)
		WREN_BIND_SINGLETON("hideLayout(_)", s_pUI);
	void HideAllLayouts() WREN_BIND_SINGLETON("hideAllLayouts()", s_pUI);
	CRef<CWidget> GetTopLayout()
		WREN_BIND_SINGLETON("getTopLayout()", s_pUI);
	CRef<CWidget> GetFocused()
		WREN_BIND_SINGLETON("getFocused()", s_pUI);
	void SetFocus(CWidget* pWidget)
		WREN_BIND_SINGLETON("setFocus(_)", s_pUI);
	void SetNavigationEnabled(bool isEnabled)
		WREN_BIND_SINGLETON("setNavigationEnabled(_)", s_pUI);
	bool IsNavigationEnabled() const
		WREN_BIND_SINGLETON("isNavigationEnabled()", s_pUI);
	void SetPointerEnabled(bool isEnabled)
		WREN_BIND_SINGLETON("setPointerEnabled(_)", s_pUI);
	bool IsPointerEnabled() const
		WREN_BIND_SINGLETON("isPointerEnabled()", s_pUI);
	CRef<CWidget> LoadLayout(const char* pPath)
		WREN_BIND_SINGLETON("loadLayout(_)", s_pUI);
	void SetReferenceResolution(float32 width, float32 height)
		WREN_BIND_SINGLETON("setReferenceResolution(_,_)", s_pUI);
	void ClearReferenceResolution()
		WREN_BIND_SINGLETON("clearReferenceResolution()", s_pUI);
	float32 GetReferenceWidth() const
		WREN_BIND_SINGLETON("getReferenceWidth()", s_pUI);
	float32 GetReferenceHeight() const
		WREN_BIND_SINGLETON("getReferenceHeight()", s_pUI);
	CFontHandle LoadFont(
		const char* pName,
		const char* pAtlasFilename,
		const char* pMetricsFilename)
		WREN_BIND_SINGLETON("loadFont(_,_,_)", s_pUI);
	uint32 GetViewportWidth() const
		WREN_BIND_SINGLETON("getViewportWidth()", s_pUI);
	uint32 GetViewportHeight() const
		WREN_BIND_SINGLETON("getViewportHeight()", s_pUI);
	float32 GetSafeAreaX() const
		WREN_BIND_SINGLETON("getSafeAreaX()", s_pUI);
	float32 GetSafeAreaY() const
		WREN_BIND_SINGLETON("getSafeAreaY()", s_pUI);
	float32 GetSafeAreaWidth() const
		WREN_BIND_SINGLETON("getSafeAreaWidth()", s_pUI);
	float32 GetSafeAreaHeight() const
		WREN_BIND_SINGLETON("getSafeAreaHeight()", s_pUI);
	uint32 GetScreenWidth() const
		WREN_BIND_SINGLETON("getScreenWidth()", s_pUI);
	uint32 GetScreenHeight() const
		WREN_BIND_SINGLETON("getScreenHeight()", s_pUI);
	float32 MeasureText(
		CFontHandle hFont,
		float32 size,
		float32 spacing,
		const char* pText)
		WREN_BIND_SINGLETON("measureText(_,_,_,_)", s_pUI);
	float32 GetTextAscent(CFontHandle hFont, float32 size)
		WREN_BIND_SINGLETON("getTextAscent(_,_)", s_pUI);
	float32 GetTextDescent(CFontHandle hFont, float32 size)
		WREN_BIND_SINGLETON("getTextDescent(_,_)", s_pUI);

	static const int32 s_MaxLayouts = 4;
	static const int32 s_MaxWidgets = 2048;
	static const int32 s_MaxClipDepth = 8;
private:
	struct LayoutEntry_t
	{
		CRef<CWidget> m_pRoot;
		CRef<CWidget> m_pFocusedWidget;
		bool m_IsModal;
		bool m_IsWorldAnchorVisible;
		bool m_HasAnchoredLayout;
		float32 m_WorldAnchorNdcZ;
		float32 m_AnchoredX;
		float32 m_AnchoredY;
		float32 m_AnchoredWidth;
		float32 m_AnchoredHeight;
		float32 m_PreferredWidth;
		float32 m_PreferredHeight;

		LayoutEntry_t() :
			m_pFocusedWidget(nullptr),
			m_IsModal(false),
			m_IsWorldAnchorVisible(false),
			m_HasAnchoredLayout(false),
			m_WorldAnchorNdcZ(0.0f),
			m_AnchoredX(0.0f),
			m_AnchoredY(0.0f),
			m_AnchoredWidth(0.0f),
			m_AnchoredHeight(0.0f),
			m_PreferredWidth(0.0f),
			m_PreferredHeight(0.0f)
		{
		}
	};

	LayoutEntry_t* GetTopLayoutSlot();
	float32 GetExpandedWidth() const;
	float32 GetExpandedHeight() const;
	bool ContainsWidget(CWidget* pRoot, CWidget* pTarget);
	void EnsureLayout(CUIRenderer& ui);
	bool LayoutTree(CUIRenderer& ui, CWidget* pRoot);
	bool LayoutChildren(
		CUIRenderer& ui,
		CWidget* pParent,
		const WidgetRect_t& rect,
		int32& outCount);
	WidgetRect_t ResolveChildRect(
		CUIRenderer& ui,
		CWidget* pChild,
		const WidgetRect_t& parentRect);
	void ClearLayoutDirty(CWidget* pWidget);
	bool UpdateAnchoredLayout(
		CUIRenderer& ui,
		LayoutEntry_t& entry,
		CWidget* pRoot,
		bool spaceChanged);
	bool ProjectWorldAnchor(
		CWidget* pRoot,
		float32& outUiX,
		float32& outUiY,
		float32& outNdcZ,
		float32& outViewDepth,
		float32& outFovY);
	void ShiftWidgetRect(
		CWidget* pWidget,
		float32 deltaX,
		float32 deltaY);
	bool IsWorldAnchoredRoot(CWidget* pWidget);
	void DrawWidget(
		CWidget* pWidget,
		const WidgetRect_t& clipRect,
		bool hasClip,
		int32 clipDepth);
	bool IsChainVisibleAndEnabled(CWidget* pWidget);
	bool IsFocusEligible(CWidget* pWidget);
	void CollectFocusCandidates(
		CWidget* pWidget,
		CUtlVector<CWidget*>& candidates);
	void RebuildFocusCandidates();
	void ClearActivatedLatches();
	void ClearActivatedInTree(CWidget* pWidget);
	void ClearHover();
	void ClearPointerCapture();
	CWidget* HitTestWidget(
		CWidget* pWidget,
		float32 x,
		float32 y,
		bool hasClip,
		const WidgetRect_t& clip);
	bool IsPointInWidget(CWidget* pWidget, float32 x, float32 y);
	void MoveFocus(FocusDirection_t::Enum direction);
	void CycleFocus(bool isPrevious);
	void SyncMouseButtons(IInput& input);
	static CButtonWidget* AsButton(CWidget* pWidget);

	LayoutEntry_t m_Layouts[s_MaxLayouts];
	CUtlVector<CWidget*> m_FocusCandidates;
	CUIRenderer* m_pRenderer;
	CRef<CWidget> m_pHoveredWidget;
	CRef<CWidget> m_pCaptureWidget;
	CRef<CButtonWidget> m_pPointerPressedButton;
	CRef<CButtonWidget> m_pKeyboardPressedButton;
	ReferenceMode_t::Enum m_ReferenceMode;
	int32 m_LayoutCount;
	CFontHandle m_hDefaultFont;
	int32 m_PointerPressButton;
	float32 m_ReferenceWidth;
	float32 m_ReferenceHeight;
	float32 m_Width;
	float32 m_Height;
	float32 m_Scale;
	float32 m_OffsetX;
	float32 m_OffsetY;
	float32 m_CachedScale;
	float32 m_CachedViewportWidth;
	float32 m_CachedViewportHeight;
	float32 m_CachedExpandedWidth;
	float32 m_CachedExpandedHeight;
	bool m_IsNavigationEnabled;
	bool m_IsPointerEnabled;
	bool m_HasSpaceCache;
	bool m_PreviousMouseButtons[8];
	bool m_CandidatesDirty;
	bool m_IsModalMouseCaptureActive;
	bool m_WasMouseCapturedBeforeModal;
};

#endif // UI_MANAGER_H
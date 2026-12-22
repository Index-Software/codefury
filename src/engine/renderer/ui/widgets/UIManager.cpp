//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/widgets/UIManager.h"
#include "config/ConfigVar.h"
#include "Maths.h"
#include "Matrix4.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Camera.h"
#include "ecs/components/Transform.h"
#include "input/Input.h"
#include "scene/Scene.h"
#include "renderer/ui/widgets/ButtonWidget.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/UILayoutSerializer.h"
#include "renderer/ui/widgets/Widget.h"
#include "utils/Utils.h"
#include "dbg.h"

static const int32 s_KeyEnter = 257;
static const int32 s_KeyTab = 258;
static const int32 s_KeyRight = 262;
static const int32 s_KeyLeft = 263;
static const int32 s_KeyDown = 264;
static const int32 s_KeyUp = 265;
static const int32 s_KeyKeypadEnter = 335;
static const int32 s_KeyShiftLeft = 340;
static const int32 s_KeyShiftRight = 344;
static const int32 s_KeyW = 87;
static const int32 s_KeyA = 65;
static const int32 s_KeyS = 83;
static const int32 s_KeyD = 68;
static const int32 s_MouseButtonCount = 8;

static CConfigVar s_uiSafeInset(
	"ui_safe_inset",
	0.05f,
	ConfigVarArchive,
	0.0f,
	0.25f);

static WidgetRect_t IntersectRect(
	const WidgetRect_t& first,
	const WidgetRect_t& second)
{
	float32 x0 = first.m_X > second.m_X ? first.m_X : second.m_X;
	float32 y0 = first.m_Y > second.m_Y ? first.m_Y : second.m_Y;
	float32 right0 = first.m_X + first.m_Width;
	float32 right1 = second.m_X + second.m_Width;
	float32 top0 = first.m_Y + first.m_Height;
	float32 top1 = second.m_Y + second.m_Height;
	float32 x1 = right0 < right1 ? right0 : right1;
	float32 y1 = top0 < top1 ? top0 : top1;
	WidgetRect_t result;
	result.m_X = x0;
	result.m_Y = y0;
	result.m_Width = x1 > x0 ? x1 - x0 : 0.0f;
	result.m_Height = y1 > y0 ? y1 - y0 : 0.0f;

	return result;
}

static WidgetRect_t SafeAreaRect(const CUIManager& manager)
{
	WidgetRect_t result;
	result.m_X = manager.GetSafeAreaX();
	result.m_Y = manager.GetSafeAreaY();
	result.m_Width = manager.GetSafeAreaWidth();
	result.m_Height = manager.GetSafeAreaHeight();

	return result;
}

CUIManager::CUIManager() :
	m_FocusCandidates(),
	m_pRenderer(nullptr),
	m_pHoveredWidget(),
	m_pCaptureWidget(),
	m_pPointerPressedButton(),
	m_pKeyboardPressedButton(),
	m_ReferenceMode(ReferenceMode_t::Auto),
	m_LayoutCount(0),
	m_hDefaultFont(s_InvalidFontHandle),
	m_PointerPressButton(-1),
	m_ReferenceWidth(0.0f),
	m_ReferenceHeight(0.0f),
	m_Width(0.0f),
	m_Height(0.0f),
	m_Scale(1.0f),
	m_OffsetX(0.0f),
	m_OffsetY(0.0f),
	m_CachedScale(0.0f),
	m_CachedViewportWidth(0.0f),
	m_CachedViewportHeight(0.0f),
	m_CachedExpandedWidth(0.0f),
	m_CachedExpandedHeight(0.0f),
	m_IsNavigationEnabled(true),
	m_IsPointerEnabled(true),
	m_HasSpaceCache(false),
	m_CandidatesDirty(true),
	m_IsModalMouseCaptureActive(false),
	m_WasMouseCapturedBeforeModal(false)
{
	Set(this);

	for (int32 i = 0; i < s_MouseButtonCount; i++)
	{
		m_PreviousMouseButtons[i] = false;
	}

	m_FocusCandidates.EnsureCapacity(s_MaxWidgets);
}

CUIManager::~CUIManager()
{
	Shutdown();
}

bool CUIManager::Init(CUIRenderer& renderer)
{
	m_pRenderer = &renderer;
	m_hDefaultFont = renderer.GetDefaultFont();

	return true;
}

void CUIManager::Shutdown()
{
	HideAllLayouts();
	m_pRenderer = nullptr;
}

void CUIManager::Update(IInput& input)
{
	LayoutEntry_t* pTop = GetTopLayoutSlot();
	bool isTopModal = pTop && pTop->m_IsModal;
	if (isTopModal)
	{
		if (!m_IsModalMouseCaptureActive)
		{
			m_WasMouseCapturedBeforeModal = input.GetMouseCaptured();
			m_IsModalMouseCaptureActive = true;
		}

		if (input.GetMouseCaptured())
		{
			input.SetMouseCaptured(false);
		}
	}
	else if (m_IsModalMouseCaptureActive)
	{
		input.SetMouseCaptured(m_WasMouseCapturedBeforeModal);
		m_IsModalMouseCaptureActive = false;
	}

	if (!m_pRenderer)
	{
		SyncMouseButtons(input);

		return;
	}

	EnsureLayout(*m_pRenderer);
	pTop = GetTopLayoutSlot();
	if (!pTop || !pTop->m_pRoot.Get())
	{
		ClearHover();
		ClearPointerCapture();
		if (m_pKeyboardPressedButton.IsValid())
		{
			m_pKeyboardPressedButton.Get()->SetPressedState(false);
			m_pKeyboardPressedButton.Reset();
		}

		SyncMouseButtons(input);

		return;
	}

	if (m_CandidatesDirty)
	{
		RebuildFocusCandidates();
	}

	ClearActivatedLatches();

	CWidget* pRoot = pTop->m_pRoot.Get();
	if (pTop->m_pFocusedWidget.IsValid())
	{
		CWidget* pFocused = pTop->m_pFocusedWidget.Get();
		if (!ContainsWidget(pRoot, pFocused) || !IsFocusEligible(pFocused))
		{
			pFocused->SetFocusedState(false);
			pTop->m_pFocusedWidget.Reset();
		}
		else
		{
			pFocused->SetFocusedState(true);
		}
	}

	if (m_pHoveredWidget.IsValid())
	{
		CWidget* pHovered = m_pHoveredWidget.Get();
		if (!ContainsWidget(pRoot, pHovered) ||
			!IsChainVisibleAndEnabled(pHovered) ||
			pHovered->IsIgnorePointer())
		{
			ClearHover();
		}
	}

	if (m_pCaptureWidget.IsValid() &&
		(!ContainsWidget(pRoot, m_pCaptureWidget.Get()) ||
			IsWorldAnchoredRoot(m_pCaptureWidget.Get())))
	{
		ClearPointerCapture();
	}

	bool currentButtons[s_MouseButtonCount];
	for (int32 i = 0; i < s_MouseButtonCount; i++)
	{
		currentButtons[i] = input.IsMouseButtonDown(i);
	}

	if (m_IsPointerEnabled && !input.GetMouseCaptured())
	{
		float32 scale = m_Scale;
		if (scale <= 0.0f)
		{
			scale = 1.0f;
		}

		Viewport_t viewport = m_pRenderer->GetRendererViewport();
		float32 uiX = (input.GetMouseX() - viewport.m_X -
			m_OffsetX) / scale;
		float32 uiY = (viewport.m_Height -
			(input.GetMouseY() - viewport.m_Y) -
			m_OffsetY) / scale;
		WidgetRect_t clip;
		clip.m_X = 0.0f;
		clip.m_Y = 0.0f;
		clip.m_Width = 0.0f;
		clip.m_Height = 0.0f;
		CWidget* pHit = HitTestWidget(pRoot, uiX, uiY, false, clip);
		if (pHit != m_pHoveredWidget.Get())
		{
			ClearHover();
			if (pHit)
			{
				pHit->SetHoveredState(true);
				m_pHoveredWidget.Reset(pHit);
			}
		}

		for (int32 i = 0; i < s_MouseButtonCount; i++)
		{
			if (currentButtons[i] && !m_PreviousMouseButtons[i] &&
				m_PointerPressButton < 0 && pHit)
			{
				m_pCaptureWidget.Reset(pHit);
				m_PointerPressButton = i;
				if (pHit->IsFocusable())
				{
					SetFocus(pHit);
				}

				CButtonWidget* pPressedButton = AsButton(pHit);
				if (pPressedButton)
				{
					pPressedButton->SetPressedState(true);
					m_pPointerPressedButton.Reset(pPressedButton);
				}
			}
		}

		if (m_PointerPressButton >= 0 &&
			!currentButtons[m_PointerPressButton] &&
			m_PreviousMouseButtons[m_PointerPressButton])
		{
			if (m_pCaptureWidget.IsValid() &&
				IsPointInWidget(m_pCaptureWidget.Get(), uiX, uiY))
			{
				CButtonWidget* pReleasedButton =
					AsButton(m_pCaptureWidget.Get());
				if (pReleasedButton)
				{
					pReleasedButton->SetWasActivatedState(true);
					pReleasedButton->SetPressedState(false);
				}

				if (m_pCaptureWidget.Get()->IsFocusable())
				{
					SetFocus(m_pCaptureWidget.Get());
				}
			}

			ClearPointerCapture();
		}
	}
	else
	{
		ClearHover();
		ClearPointerCapture();
	}

	for (int32 i = 0; i < s_MouseButtonCount; i++)
	{
		m_PreviousMouseButtons[i] = currentButtons[i];
	}

	if (m_IsNavigationEnabled)
	{
		bool isShiftHeld = input.IsKeyDown(s_KeyShiftLeft) ||
			input.IsKeyDown(s_KeyShiftRight);
		if (input.WasKeyPressed(s_KeyTab))
		{
			CycleFocus(isShiftHeld);
		}
		else if (input.WasKeyPressed(s_KeyUp) ||
			input.WasKeyPressed(s_KeyW))
		{
			MoveFocus(FocusDirection_t::Up);
		}
		else if (input.WasKeyPressed(s_KeyDown) ||
			input.WasKeyPressed(s_KeyS))
		{
			MoveFocus(FocusDirection_t::Down);
		}
		else if (input.WasKeyPressed(s_KeyLeft) ||
			input.WasKeyPressed(s_KeyA))
		{
			MoveFocus(FocusDirection_t::Left);
		}
		else if (input.WasKeyPressed(s_KeyRight) ||
			input.WasKeyPressed(s_KeyD))
		{
			MoveFocus(FocusDirection_t::Right);
		}

		CButtonWidget* pFocusedButton =
			AsButton(pTop->m_pFocusedWidget.Get());
		if (pFocusedButton &&
			(input.WasKeyPressed(s_KeyEnter) ||
				input.WasKeyPressed(s_KeyKeypadEnter)))
		{
			pFocusedButton->SetWasActivatedState(true);
		}
	}

	bool isConfirmHeld = m_IsNavigationEnabled &&
		(input.IsKeyDown(s_KeyEnter) || input.IsKeyDown(s_KeyKeypadEnter));
	CButtonWidget* pDesiredButton = isConfirmHeld
		? AsButton(pTop->m_pFocusedWidget.Get())
		: nullptr;
	if (m_pKeyboardPressedButton.IsValid() &&
		m_pKeyboardPressedButton.Get() != pDesiredButton &&
		m_pKeyboardPressedButton.Get() != m_pPointerPressedButton.Get())
	{
		m_pKeyboardPressedButton.Get()->SetPressedState(false);
	}

	m_pKeyboardPressedButton.Reset(pDesiredButton);
	if (pDesiredButton)
	{
		pDesiredButton->SetPressedState(true);
	}
}

void CUIManager::Draw()
{
	if (!m_pRenderer || m_LayoutCount == 0)
	{
		return;
	}

	BeginUIFrame(*m_pRenderer);
	EnsureLayout(*m_pRenderer);
	WidgetRect_t clipRect;
	clipRect.m_X = 0.0f;
	clipRect.m_Y = 0.0f;
	clipRect.m_Width = 0.0f;
	clipRect.m_Height = 0.0f;
	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		CWidget* pRoot = m_Layouts[i].m_pRoot.Get();
		if (pRoot && pRoot->IsWorldAnchored())
		{
			continue;
		}

		DrawWidget(pRoot, clipRect, false, 0);
	}

	m_pRenderer->ResetClipRect();
	EndUIFrame(*m_pRenderer);
}

void CUIManager::DrawWorldAnchored()
{
	if (!m_pRenderer || m_LayoutCount == 0)
	{
		return;
	}

	bool hasAnchored = false;
	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		CWidget* pRoot = m_Layouts[i].m_pRoot.Get();
		if (pRoot && pRoot->IsWorldAnchored())
		{
			hasAnchored = true;

			break;
		}
	}

	if (!hasAnchored)
	{
		return;
	}

	BeginUIFrame(*m_pRenderer);
	EnsureLayout(*m_pRenderer);
	WidgetRect_t clipRect;
	clipRect.m_X = 0.0f;
	clipRect.m_Y = 0.0f;
	clipRect.m_Width = 0.0f;
	clipRect.m_Height = 0.0f;
	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		CWidget* pRoot = m_Layouts[i].m_pRoot.Get();
		if (!pRoot || !pRoot->IsWorldAnchored() ||
			!m_Layouts[i].m_IsWorldAnchorVisible)
		{
			continue;
		}

		float32 textScale = 1.0f;
		if (pRoot->GetWorldHeight() > 0.0f &&
			m_Layouts[i].m_PreferredHeight > 0.0f)
		{
			textScale = m_Layouts[i].m_AnchoredHeight /
				m_Layouts[i].m_PreferredHeight;
		}

		m_pRenderer->SetWorldAnchorDepth(m_Layouts[i].m_WorldAnchorNdcZ);
		m_pRenderer->SetTextScale(textScale);
		DrawWidget(pRoot, clipRect, false, 0);
		m_pRenderer->SetTextScale(1.0f);
		m_pRenderer->ClearWorldAnchorDepth();
	}

	m_pRenderer->ResetClipRect();
	EndUIFrame(*m_pRenderer);
}

void CUIManager::BeginUIFrame(CUIRenderer& renderer)
{
	if (!m_pRenderer)
	{
		return;
	}

	Viewport_t viewport = renderer.GetRendererViewport();
	float32 viewportWidth = float32(viewport.m_Width);
	float32 viewportHeight = float32(viewport.m_Height);

	if (m_ReferenceMode == ReferenceMode_t::Auto &&
		!(m_ReferenceWidth > 0.0f && m_ReferenceHeight > 0.0f) &&
		viewportWidth > 0.0f &&
		viewportHeight > 0.0f)
	{
		m_ReferenceWidth = viewportWidth;
		m_ReferenceHeight = viewportHeight;
		m_ReferenceMode = ReferenceMode_t::Explicit;
	}

	if (m_ReferenceWidth > 0.0f && m_ReferenceHeight > 0.0f)
	{
		m_Width = m_ReferenceWidth;
		m_Height = m_ReferenceHeight;
		m_Scale = CMaths::Min(
			viewportWidth / m_Width,
			viewportHeight / m_Height);
		m_OffsetX = (viewportWidth - m_Width * m_Scale) * 0.5f;
		m_OffsetY = (viewportHeight - m_Height * m_Scale) * 0.5f;
	}
	else
	{
		m_Width = viewportWidth;
		m_Height = viewportHeight;
		m_Scale = 1.0f;
		m_OffsetX = 0.0f;
		m_OffsetY = 0.0f;
	}

	float32 marginX = m_OffsetX / m_Scale;
	float32 marginY = m_OffsetY / m_Scale;
	renderer.SetSpaceTransform(m_Scale, m_OffsetX, m_OffsetY);
	renderer.BeginFrame(CMaths::Orthographic(
		-marginX,
		m_Width + marginX,
		-marginY,
		m_Height + marginY,
		-1.0f,
		1.0f));
}

void CUIManager::EndUIFrame(CUIRenderer& renderer)
{
	renderer.EndFrame();
}

void CUIManager::ShowLayout(CWidget* pRoot)
{
	if (!pRoot)
	{
		Error("[CUIManager::ShowLayout] Null layout root\n");

		return;
	}

	if (pRoot->GetParent().IsValid())
	{
		Error("[CUIManager::ShowLayout] Layout root already has a parent\n");

		return;
	}

	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		if (m_Layouts[i].m_pRoot.Get() == pRoot)
		{
			HideLayout(pRoot);

			break;
		}
	}

	if (m_LayoutCount >= s_MaxLayouts)
	{
		Error("[CUIManager::ShowLayout] Layout stack is full\n");

		return;
	}

	LayoutEntry_t& layout = m_Layouts[m_LayoutCount];
	layout.m_pRoot.Reset(pRoot);
	layout.m_pFocusedWidget.Reset();
	layout.m_IsModal = pRoot->IsModal();
	m_LayoutCount++;
	pRoot->SetLayoutDirty();
	m_CandidatesDirty = true;
	m_FocusCandidates.RemoveAll();
	CollectFocusCandidates(pRoot, m_FocusCandidates);
	if (m_FocusCandidates.Count() > 0)
	{
		CWidget* pFirst = m_FocusCandidates[0];
		layout.m_pFocusedWidget.Reset(pFirst);
		pFirst->SetFocusedState(true);
	}
}

void CUIManager::ShowModalLayout(CWidget* pRoot)
{
	ShowLayout(pRoot);

	LayoutEntry_t* pTop = GetTopLayoutSlot();
	if (pRoot && !pRoot->GetParent().IsValid() && pTop &&
		pTop->m_pRoot.Get() == pRoot)
	{
		pTop->m_IsModal = true;
	}
}

void CUIManager::HideLayout(CWidget* pRoot)
{
	int32 index = -1;
	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		if (m_Layouts[i].m_pRoot.Get() == pRoot)
		{
			index = i;

			break;
		}
	}

	if (index < 0)
	{
		Error("[CUIManager::HideLayout] Layout root is not shown\n");

		return;
	}

	ClearHover();
	ClearPointerCapture();
	if (m_pKeyboardPressedButton.IsValid())
	{
		m_pKeyboardPressedButton.Get()->SetPressedState(false);
		m_pKeyboardPressedButton.Reset();
	}

	if (m_Layouts[index].m_pFocusedWidget.IsValid())
	{
		m_Layouts[index].m_pFocusedWidget.Get()->SetFocusedState(false);
	}

	for (int32 i = index; i < m_LayoutCount - 1; i++)
	{
		m_Layouts[i] = m_Layouts[i + 1];
	}

	m_LayoutCount--;
	m_Layouts[m_LayoutCount] = LayoutEntry_t();
	m_CandidatesDirty = true;
}

void CUIManager::HideAllLayouts()
{
	ClearHover();
	ClearPointerCapture();
	if (m_pKeyboardPressedButton.IsValid())
	{
		m_pKeyboardPressedButton.Get()->SetPressedState(false);
		m_pKeyboardPressedButton.Reset();
	}

	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		if (m_Layouts[i].m_pFocusedWidget.IsValid())
		{
			m_Layouts[i].m_pFocusedWidget.Get()->SetFocusedState(false);
		}

		m_Layouts[i] = LayoutEntry_t();
	}

	m_LayoutCount = 0;
	m_HasSpaceCache = false;
	m_CandidatesDirty = true;
	m_FocusCandidates.RemoveAll();
}

CRef<CWidget> CUIManager::GetTopLayout()
{
	LayoutEntry_t* pTop = GetTopLayoutSlot();

	return pTop ? CRef<CWidget>(pTop->m_pRoot.Get()) : CRef<CWidget>();
}

CRef<CWidget> CUIManager::GetFocused()
{
	LayoutEntry_t* pTop = GetTopLayoutSlot();
	if (!pTop || !pTop->m_pFocusedWidget.IsValid())
	{
		return CRef<CWidget>();
	}

	return CRef<CWidget>(pTop->m_pFocusedWidget.Get());
}

void CUIManager::SetFocus(CWidget* pWidget)
{
	LayoutEntry_t* pTop = GetTopLayoutSlot();
	if (!pTop)
	{
		return;
	}

	if (pWidget && !ContainsWidget(pTop->m_pRoot.Get(), pWidget))
	{
		Error("[CUIManager::SetFocus] Widget is not in the top layout\n");

		return;
	}

	if (pWidget && IsWorldAnchoredRoot(pWidget))
	{
		Error("[CUIManager::SetFocus] Widget is in a world-anchored layout\n");

		return;
	}

	if (pTop->m_pFocusedWidget.IsValid())
	{
		pTop->m_pFocusedWidget.Get()->SetFocusedState(false);
	}

	pTop->m_pFocusedWidget.Reset(pWidget);
	if (pWidget)
	{
		pWidget->SetFocusedState(true);
	}
}

void CUIManager::SetNavigationEnabled(bool isEnabled)
{
	m_IsNavigationEnabled = isEnabled;
}

bool CUIManager::IsNavigationEnabled() const
{
	return m_IsNavigationEnabled;
}

void CUIManager::SetPointerEnabled(bool isEnabled)
{
	m_IsPointerEnabled = isEnabled;
}

bool CUIManager::IsPointerEnabled() const
{
	return m_IsPointerEnabled;
}

CRef<CWidget> CUIManager::LoadLayout(const char* pPath)
{
	if (!pPath)
	{
		Error("[CUIManager::LoadLayout] field \"path\": null path\n");

		return CRef<CWidget>();
	}

	if (!m_pRenderer)
	{
		Error(
			"[CUIManager::LoadLayout] field \"path\": UI is "
			"not initialized for '%s'\n",
			pPath);

		return CRef<CWidget>();
	}

	const CUtlVector<uint8> bytes =
		CUtils::ReadBinaryFile(CFixedString(pPath));
	if (bytes.Count() == 0)
	{
		Error(
			"[CUIManager::LoadLayout] field \"path\": "
			"failed to read layout '%s'\n",
			pPath);

		return CRef<CWidget>();
	}

	UILayoutData_t layoutData;
	if (!CUILayoutSerializer::Deserialize(bytes, layoutData))
	{
		Error(
			"[CUIManager::LoadLayout] failed to load "
			"layout '%s'\n",
			pPath);

		return CRef<CWidget>();
	}

	CRef<CWidget> root;
	CUtlVector<CWidget*> widgetPath;
	widgetPath.SetCount(layoutData.m_Widgets.Count());
	for (int32 i = 0; i < layoutData.m_Widgets.Count(); i++)
	{
		const UIWidgetData_t& widgetData = layoutData.m_Widgets[i];
		CRef<CWidget> widget = CUIWidgetRegistry::Create(
			widgetData.m_TypeName.c_str());
		if (!widget.IsValid())
		{
			Error(
				"[CUIManager::LoadLayout] field \"type\": "
				"widget %d has unknown type '%s' in '%s'\n",
				i,
				widgetData.m_TypeName.c_str(),
				pPath);

			return CRef<CWidget>();
		}

		if (widgetData.m_HasName)
		{
			widget->SetName(widgetData.m_Name.c_str());
		}

		for (int32 p = 0; p < widgetData.m_Properties.Count(); p++)
		{
			const UIPropertyData_t& property =
				widgetData.m_Properties[p];
			if (!widget->ApplyUIProperty(
					property.m_Name.c_str(),
					property.m_Value))
			{
				Error(
					"[CUIManager::LoadLayout] field "
					"\"property\": widget %d type '%s' "
					"property '%s' could not be applied "
					"in '%s'\n",
					i,
					widgetData.m_TypeName.c_str(),
					property.m_Name.c_str(),
					pPath);

				return CRef<CWidget>();
			}
		}

		if (!widget->ResolveFontName(*m_pRenderer))
		{
			Error(
				"[CUIManager::LoadLayout] field \"fontName\": "
				"widget %d in '%s'\n",
				i,
				pPath);

			return CRef<CWidget>();
		}

		if (widgetData.m_Depth == 0)
		{
			if (root.IsValid())
			{
				Error(
					"[CUIManager::LoadLayout] field "
					"\"root\": multiple roots in '%s'\n",
					pPath);

				return CRef<CWidget>();
			}

			root = widget;
		}
		else
		{
			CWidget* pParent =
				widgetPath[widgetData.m_Depth - 1];
			pParent->AddChild(widget.Get());
		}

		widgetPath[widgetData.m_Depth] = widget.Get();
	}

	root->SetModal(layoutData.m_IsModal);
	if (layoutData.m_IsUseSafeArea)
	{
		root->SetUseSafeArea(true);
	}

	return root;
}

void CUIManager::SetReferenceResolution(float32 width, float32 height)
{
	if (width <= 0.0f || height <= 0.0f)
	{
		ClearReferenceResolution();

		return;
	}

	m_ReferenceWidth = width;
	m_ReferenceHeight = height;
	m_ReferenceMode = ReferenceMode_t::Explicit;
}

void CUIManager::ClearReferenceResolution()
{
	m_ReferenceWidth = 0.0f;
	m_ReferenceHeight = 0.0f;
	m_ReferenceMode = ReferenceMode_t::Exact;
}

float32 CUIManager::GetReferenceWidth() const
{
	return m_ReferenceWidth;
}

float32 CUIManager::GetReferenceHeight() const
{
	return m_ReferenceHeight;
}

CFontHandle CUIManager::LoadFont(
	const char* pName,
	const char* pAtlasFilename,
	const char* pMetricsFilename)
{
	if (!m_pRenderer)
	{
		Error("[CUIManager::LoadFont] UI is not initialized\n");

		return s_InvalidFontHandle;
	}

	return m_pRenderer->LoadFont(pName, pAtlasFilename, pMetricsFilename);
}

uint32 CUIManager::GetViewportWidth() const
{
	if (!m_pRenderer)
	{
		return 0;
	}

	if (m_ReferenceWidth > 0.0f)
	{
		return uint32(m_ReferenceWidth);
	}

	return m_pRenderer->GetViewportWidth();
}

uint32 CUIManager::GetViewportHeight() const
{
	if (!m_pRenderer)
	{
		return 0;
	}

	if (m_ReferenceHeight > 0.0f)
	{
		return uint32(m_ReferenceHeight);
	}

	return m_pRenderer->GetViewportHeight();
}

float32 CUIManager::GetSafeAreaX() const
{
	if (!m_pRenderer)
	{
		return 0.0f;
	}

	return float32(GetViewportWidth()) * s_uiSafeInset.GetFloat();
}

float32 CUIManager::GetSafeAreaY() const
{
	if (!m_pRenderer)
	{
		return 0.0f;
	}

	return float32(GetViewportHeight()) * s_uiSafeInset.GetFloat();
}

float32 CUIManager::GetSafeAreaWidth() const
{
	if (!m_pRenderer)
	{
		return 0.0f;
	}

	return float32(GetViewportWidth()) *
		(1.0f - 2.0f * s_uiSafeInset.GetFloat());
}

float32 CUIManager::GetSafeAreaHeight() const
{
	if (!m_pRenderer)
	{
		return 0.0f;
	}

	return float32(GetViewportHeight()) *
		(1.0f - 2.0f * s_uiSafeInset.GetFloat());
}

uint32 CUIManager::GetScreenWidth() const
{
	if (!m_pRenderer)
	{
		return 0;
	}

	return m_pRenderer->GetViewportWidth();
}

uint32 CUIManager::GetScreenHeight() const
{
	if (!m_pRenderer)
	{
		return 0;
	}

	return m_pRenderer->GetViewportHeight();
}

float32 CUIManager::MeasureText(
	CFontHandle hFont,
	float32 size,
	float32 spacing,
	const char* pText)
{
	if (!m_pRenderer || !pText)
	{
		return 0.0f;
	}

	CFontHandle previousFont = m_pRenderer->GetCurrentFont();
	float32 previousSize = m_pRenderer->GetFontSize();
	float32 previousSpacing = m_pRenderer->GetLetterSpacing();
	if (hFont != s_InvalidFontHandle)
	{
		m_pRenderer->SetFont(hFont);
	}

	m_pRenderer->SetFontSize(size);
	m_pRenderer->SetLetterSpacing(spacing);
	float32 width = m_pRenderer->MeasureTextWidth(pText);

	m_pRenderer->SetLetterSpacing(previousSpacing);
	m_pRenderer->SetFontSize(previousSize);
	if (previousFont != s_InvalidFontHandle)
	{
		m_pRenderer->SetFont(previousFont);
	}
	else
	{
		m_pRenderer->SetFont(m_pRenderer->GetDefaultFont());
	}

	return width;
}

float32 CUIManager::GetTextAscent(CFontHandle hFont, float32 size)
{
	if (!m_pRenderer)
	{
		return 0.0f;
	}

	CFontHandle previousFont = m_pRenderer->GetCurrentFont();
	float32 previousSize = m_pRenderer->GetFontSize();
	if (hFont != s_InvalidFontHandle)
	{
		m_pRenderer->SetFont(hFont);
	}

	m_pRenderer->SetFontSize(size);
	float32 ascent = m_pRenderer->GetTextAscent();

	m_pRenderer->SetFontSize(previousSize);
	if (previousFont != s_InvalidFontHandle)
	{
		m_pRenderer->SetFont(previousFont);
	}
	else
	{
		m_pRenderer->SetFont(m_pRenderer->GetDefaultFont());
	}

	return ascent;
}

float32 CUIManager::GetTextDescent(CFontHandle hFont, float32 size)
{
	if (!m_pRenderer)
	{
		return 0.0f;
	}

	CFontHandle previousFont = m_pRenderer->GetCurrentFont();
	float32 previousSize = m_pRenderer->GetFontSize();
	if (hFont != s_InvalidFontHandle)
	{
		m_pRenderer->SetFont(hFont);
	}

	m_pRenderer->SetFontSize(size);
	float32 descent = m_pRenderer->GetTextDescent();

	m_pRenderer->SetFontSize(previousSize);
	if (previousFont != s_InvalidFontHandle)
	{
		m_pRenderer->SetFont(previousFont);
	}
	else
	{
		m_pRenderer->SetFont(m_pRenderer->GetDefaultFont());
	}

	return descent;
}

CUIManager::LayoutEntry_t* CUIManager::GetTopLayoutSlot()
{
	return m_LayoutCount > 0 ? &m_Layouts[m_LayoutCount - 1] : nullptr;
}

WidgetRect_t CUIManager::GetExpandedRect() const
{
	const float32 baseWidth =
		m_ReferenceWidth > 0.0f ? m_ReferenceWidth : m_Width;
	const float32 baseHeight =
		m_ReferenceHeight > 0.0f ? m_ReferenceHeight : m_Height;
	float32 width = baseWidth > 0.0f ? baseWidth : float32(GetViewportWidth());
	float32 height =
		baseHeight > 0.0f ? baseHeight : float32(GetViewportHeight());

	if (m_pRenderer && m_ReferenceWidth > 0.0f && m_ReferenceHeight > 0.0f)
	{
		Viewport_t viewport = m_pRenderer->GetRendererViewport();
		if (viewport.m_Width > 0 && viewport.m_Height > 0)
		{
			float32 scale = CMaths::Min(
				float32(viewport.m_Width) / m_ReferenceWidth,
				float32(viewport.m_Height) / m_ReferenceHeight);
			if (scale > 0.0f)
			{
				width = float32(viewport.m_Width) / scale;
				height = float32(viewport.m_Height) / scale;
			}
		}
	}
	else if (m_Scale > 0.0f && m_Width > 0.0f && m_Height > 0.0f)
	{
		width = m_Width + 2.0f * m_OffsetX / m_Scale;
		height = m_Height + 2.0f * m_OffsetY / m_Scale;
	}

	WidgetRect_t rect;
	rect.m_X = (baseWidth - width) * 0.5f;
	rect.m_Y = (baseHeight - height) * 0.5f;
	rect.m_Width = width;
	rect.m_Height = height;

	return rect;
}

bool CUIManager::ContainsWidget(CWidget* pRoot, CWidget* pTarget)
{
	if (!pRoot || !pTarget)
	{
		return false;
	}

	if (pRoot == pTarget)
	{
		return true;
	}

	for (int32 i = 0; i < pRoot->m_Children.Count(); i++)
	{
		if (ContainsWidget(pRoot->m_Children.Get(i), pTarget))
		{
			return true;
		}
	}

	return false;
}

void CUIManager::EnsureLayout(CUIRenderer& renderer)
{
	float32 scale = m_Scale;
	float32 viewportWidth = float32(GetViewportWidth());
	float32 viewportHeight = float32(GetViewportHeight());
	WidgetRect_t expandedRect = GetExpandedRect();
	float32 expandedWidth = expandedRect.m_Width;
	float32 expandedHeight = expandedRect.m_Height;
	bool spaceChanged = !m_HasSpaceCache ||
		scale != m_CachedScale ||
		viewportWidth != m_CachedViewportWidth ||
		viewportHeight != m_CachedViewportHeight ||
		expandedWidth != m_CachedExpandedWidth ||
		expandedHeight != m_CachedExpandedHeight;
	if (spaceChanged)
	{
		m_CachedScale = scale;
		m_CachedViewportWidth = viewportWidth;
		m_CachedViewportHeight = viewportHeight;
		m_CachedExpandedWidth = expandedWidth;
		m_CachedExpandedHeight = expandedHeight;
		m_HasSpaceCache = true;
	}

	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		CWidget* pRoot = m_Layouts[i].m_pRoot.Get();
		if (pRoot && pRoot->IsWorldAnchored())
		{
			UpdateAnchoredLayout(
				renderer, m_Layouts[i], pRoot, spaceChanged);
		}
		else if (pRoot && (spaceChanged || pRoot->IsLayoutDirty()))
		{
			LayoutTree(renderer, pRoot);
			if (i == m_LayoutCount - 1)
			{
				m_CandidatesDirty = true;
			}
		}

		LayoutEntry_t* pTop = GetTopLayoutSlot();
		if (pTop == &m_Layouts[i] && pTop->m_pFocusedWidget.IsValid() &&
			!ContainsWidget(pRoot, pTop->m_pFocusedWidget.Get()))
		{
			pTop->m_pFocusedWidget.Get()->SetFocusedState(false);
			pTop->m_pFocusedWidget.Reset();
		}
	}
}

bool CUIManager::LayoutTree(CUIRenderer& ui, CWidget* pRoot)
{
	if (!pRoot)
	{
		return false;
	}

	WidgetRect_t rootRect;
	rootRect.m_X = 0.0f;
	rootRect.m_Y = 0.0f;
	rootRect.m_Width = float32(GetViewportWidth());
	rootRect.m_Height = float32(GetViewportHeight());
	if (pRoot->IsUseSafeArea())
	{
		rootRect = IntersectRect(rootRect, SafeAreaRect(*this));
	}

	pRoot->m_RectX = rootRect.m_X;
	pRoot->m_RectY = rootRect.m_Y;
	pRoot->m_RectWidth = rootRect.m_Width;
	pRoot->m_RectHeight = rootRect.m_Height;
	ClearLayoutDirty(pRoot);
	int32 count = 1;
	if (!LayoutChildren(ui, pRoot, rootRect, count))
	{
		ClearLayoutDirty(pRoot);

		return false;
	}

	return true;
}

bool CUIManager::LayoutChildren(
	CUIRenderer& ui,
	CWidget* pParent,
	const WidgetRect_t& rect,
	int32& outCount)
{
	if (!pParent)
	{
		return true;
	}

	WidgetRect_t content;
	content.m_X = rect.m_X + pParent->m_PaddingLeft;
	content.m_Y = rect.m_Y + pParent->m_PaddingBottom;
	content.m_Width = rect.m_Width - pParent->m_PaddingLeft -
		pParent->m_PaddingRight;
	content.m_Height = rect.m_Height - pParent->m_PaddingBottom -
		pParent->m_PaddingTop;
	if (content.m_Width < 0.0f)
	{
		content.m_Width = 0.0f;
	}
	if (content.m_Height < 0.0f)
	{
		content.m_Height = 0.0f;
	}

	if (pParent->m_LayoutMode == WidgetLayoutMode_t::Vertical)
	{
		float32 cursorTop = content.m_Y + content.m_Height;
		bool placed = false;
		for (int32 i = 0; i < pParent->m_Children.Count(); i++)
		{
			CWidget* pChild = pParent->m_Children.Get(i);
			if (!pChild)
			{
				continue;
			}

			outCount++;
			if (outCount > s_MaxWidgets)
			{
				Error("[CUIManager] Widget budget exceeded (%d)\n", s_MaxWidgets);

				return false;
			}

			float32 childWidth = 0.0f;
			float32 childHeight = 0.0f;
			pChild->GetDesiredSize(ui, childWidth, childHeight);
			if (!pChild->GetVisible())
			{
				childWidth = 0.0f;
				childHeight = 0.0f;
			}
			else
			{
				if (pChild->m_SizeMode != WidgetSizeMode_t::FitContent &&
					childWidth <= 0.0f)
				{
					childWidth = content.m_Width;
				}

				if (placed)
				{
					cursorTop -= pParent->m_Spacing;
				}
				placed = true;
			}

			float32 x = content.m_X;
			if (pParent->m_LayoutAlign == WidgetAlign_t::Center)
			{
				x += (content.m_Width - childWidth) * 0.5f;
			}
			else if (pParent->m_LayoutAlign == WidgetAlign_t::Right)
			{
				x += content.m_Width - childWidth;
			}

			float32 y = cursorTop - childHeight;
			cursorTop -= childHeight;
			pChild->m_RectX = x;
			pChild->m_RectY = y;
			pChild->m_RectWidth = childWidth;
			pChild->m_RectHeight = childHeight;
			ClearLayoutDirty(pChild);
			WidgetRect_t childRect;
			childRect.m_X = x;
			childRect.m_Y = y;
			childRect.m_Width = childWidth;
			childRect.m_Height = childHeight;
			if (!LayoutChildren(ui, pChild, childRect, outCount))
			{
				return false;
			}
		}

		return true;
	}

	if (pParent->m_LayoutMode == WidgetLayoutMode_t::Horizontal)
	{
		float32 cursorX = content.m_X;
		bool placed = false;
		for (int32 i = 0; i < pParent->m_Children.Count(); i++)
		{
			CWidget* pChild = pParent->m_Children.Get(i);
			if (!pChild)
			{
				continue;
			}

			outCount++;
			if (outCount > s_MaxWidgets)
			{
				Error("[CUIManager] Widget budget exceeded (%d)\n", s_MaxWidgets);

				return false;
			}

			float32 childWidth = 0.0f;
			float32 childHeight = 0.0f;
			pChild->GetDesiredSize(ui, childWidth, childHeight);
			if (!pChild->GetVisible())
			{
				childWidth = 0.0f;
				childHeight = 0.0f;
			}
			else
			{
				if (pChild->m_SizeMode != WidgetSizeMode_t::FitContent &&
					childHeight <= 0.0f)
				{
					childHeight = content.m_Height;
				}

				if (placed)
				{
					cursorX += pParent->m_Spacing;
				}
				placed = true;
			}

			float32 y = content.m_Y;
			if (pParent->m_LayoutAlign == WidgetAlign_t::Center)
			{
				y += (content.m_Height - childHeight) * 0.5f;
			}
			else if (pParent->m_LayoutAlign == WidgetAlign_t::Right)
			{
				y += content.m_Height - childHeight;
			}

			float32 x = cursorX;
			cursorX += childWidth;
			pChild->m_RectX = x;
			pChild->m_RectY = y;
			pChild->m_RectWidth = childWidth;
			pChild->m_RectHeight = childHeight;
			ClearLayoutDirty(pChild);
			WidgetRect_t childRect;
			childRect.m_X = x;
			childRect.m_Y = y;
			childRect.m_Width = childWidth;
			childRect.m_Height = childHeight;
			if (!LayoutChildren(ui, pChild, childRect, outCount))
			{
				return false;
			}
		}

		return true;
	}

	for (int32 i = 0; i < pParent->m_Children.Count(); i++)
	{
		CWidget* pChild = pParent->m_Children.Get(i);
		if (!pChild)
		{
			continue;
		}

		outCount++;
		if (outCount > s_MaxWidgets)
		{
			Error("[CUIManager] Widget budget exceeded (%d)\n", s_MaxWidgets);

			return false;
		}

		WidgetRect_t parentRect = rect;
		if (pChild->IsUseSafeArea())
		{
			parentRect = IntersectRect(parentRect, SafeAreaRect(*this));
		}

		WidgetRect_t childRect = ResolveChildRect(ui, pChild, parentRect);
		pChild->m_RectX = childRect.m_X;
		pChild->m_RectY = childRect.m_Y;
		pChild->m_RectWidth = childRect.m_Width;
		pChild->m_RectHeight = childRect.m_Height;
		ClearLayoutDirty(pChild);
		if (!LayoutChildren(ui, pChild, childRect, outCount))
		{
			return false;
		}
	}

	return true;
}

WidgetRect_t CUIManager::ResolveChildRect(
	CUIRenderer& ui,
	CWidget* pChild,
	const WidgetRect_t& parentRect)
{
	float32 desiredWidth = 0.0f;
	float32 desiredHeight = 0.0f;
	pChild->GetDesiredSize(ui, desiredWidth, desiredHeight);
	WidgetRect_t result;
	if (pChild->m_AnchorMinX != pChild->m_AnchorMaxX)
	{
		result.m_X = parentRect.m_X +
			pChild->m_AnchorMinX * parentRect.m_Width + pChild->m_OffsetMinX;
		float32 right = parentRect.m_X +
			pChild->m_AnchorMaxX * parentRect.m_Width - pChild->m_OffsetMaxX;
		result.m_Width = right > result.m_X ? right - result.m_X : 0.0f;
	}
	else
	{
		float32 anchorX = parentRect.m_X +
			pChild->m_AnchorMinX * parentRect.m_Width + pChild->m_OffsetMinX;
		result.m_Width = desiredWidth;
		result.m_X = anchorX - pChild->m_PivotX * desiredWidth;
	}

	if (pChild->m_AnchorMinY != pChild->m_AnchorMaxY)
	{
		result.m_Y = parentRect.m_Y +
			pChild->m_AnchorMinY * parentRect.m_Height + pChild->m_OffsetMinY;
		float32 top = parentRect.m_Y +
			pChild->m_AnchorMaxY * parentRect.m_Height - pChild->m_OffsetMaxY;
		result.m_Height = top > result.m_Y ? top - result.m_Y : 0.0f;
	}
	else
	{
		float32 anchorY = parentRect.m_Y +
			pChild->m_AnchorMinY * parentRect.m_Height + pChild->m_OffsetMinY;
		result.m_Height = desiredHeight;
		result.m_Y = anchorY - pChild->m_PivotY * desiredHeight;
	}

	return result;
}

void CUIManager::ClearLayoutDirty(CWidget* pWidget)
{
	if (!pWidget)
	{
		return;
	}

	pWidget->m_IsLayoutDirty = false;
	for (int32 i = 0; i < pWidget->m_Children.Count(); i++)
	{
		ClearLayoutDirty(pWidget->m_Children.Get(i));
	}
}

bool CUIManager::UpdateAnchoredLayout(
	CUIRenderer& ui,
	LayoutEntry_t& entry,
	CWidget* pRoot,
	bool spaceChanged)
{
	float32 uiX = 0.0f;
	float32 uiY = 0.0f;
	float32 ndcZ = 0.0f;
	float32 viewDepth = 0.0f;
	float32 fovY = 0.0f;
	bool isVisible = ProjectWorldAnchor(
		pRoot, uiX, uiY, ndcZ, viewDepth, fovY);
	entry.m_IsWorldAnchorVisible = isVisible;
	entry.m_WorldAnchorNdcZ = ndcZ;
	if (!isVisible)
	{
		pRoot->m_RectX = 0.0f;
		pRoot->m_RectY = 0.0f;
		pRoot->m_RectWidth = 0.0f;
		pRoot->m_RectHeight = 0.0f;

		return false;
	}

	bool isDirty = spaceChanged || !entry.m_HasAnchoredLayout ||
		pRoot->IsLayoutDirty();
	if (isDirty)
	{
		pRoot->GetDesiredSize(
			ui, entry.m_PreferredWidth, entry.m_PreferredHeight);
	}

	float32 width = entry.m_PreferredWidth;
	float32 height = entry.m_PreferredHeight;
	if (pRoot->GetWorldHeight() > 0.0f &&
		entry.m_PreferredHeight > 0.0f &&
		viewDepth > 0.0f &&
		fovY > 0.0f && fovY < 180.0f)
	{
		float32 tanHalfFov = CMaths::Tan(fovY * 0.5f * CMaths::Deg2Rad);
		if (tanHalfFov > 0.0f)
		{
			float32 scale = m_Scale > 0.0f ? m_Scale : 1.0f;
			float32 pxPerMeter = float32(GetViewportHeight()) * 0.5f /
				(tanHalfFov * viewDepth);
			height = pRoot->GetWorldHeight() * pxPerMeter / scale;
			width = height *
				(entry.m_PreferredWidth / entry.m_PreferredHeight);
		}
	}

	float32 rootX = uiX - pRoot->m_PivotX * width;
	float32 rootY = uiY - pRoot->m_PivotY * height;
	bool sizeChanged = !entry.m_HasAnchoredLayout ||
		CMaths::Abs(width - entry.m_AnchoredWidth) > 0.5f ||
		CMaths::Abs(height - entry.m_AnchoredHeight) > 0.5f;
	if (isDirty || sizeChanged)
	{
		pRoot->m_RectX = rootX;
		pRoot->m_RectY = rootY;
		pRoot->m_RectWidth = width;
		pRoot->m_RectHeight = height;
		ClearLayoutDirty(pRoot);
		WidgetRect_t rootRect;
		rootRect.m_X = rootX;
		rootRect.m_Y = rootY;
		rootRect.m_Width = width;
		rootRect.m_Height = height;
		int32 count = 1;
		if (!LayoutChildren(ui, pRoot, rootRect, count))
		{
			ClearLayoutDirty(pRoot);
		}

		entry.m_AnchoredX = rootX;
		entry.m_AnchoredY = rootY;
		entry.m_AnchoredWidth = width;
		entry.m_AnchoredHeight = height;
		entry.m_HasAnchoredLayout = true;

		return true;
	}

	ShiftWidgetRect(
		pRoot, rootX - entry.m_AnchoredX, rootY - entry.m_AnchoredY);
	entry.m_AnchoredX = rootX;
	entry.m_AnchoredY = rootY;

	return true;
}

bool CUIManager::ProjectWorldAnchor(
	CWidget* pRoot,
	float32& outUiX,
	float32& outUiY,
	float32& outNdcZ,
	float32& outViewDepth,
	float32& outFovY)
{
	outUiX = 0.0f;
	outUiY = 0.0f;
	outNdcZ = 0.0f;
	outViewDepth = 0.0f;
	outFovY = 0.0f;
	CEntityRegistry* pRegistry =
		CWrenBindSingleton<CEntityRegistry>::s_pInstance;
	CScene* pScene = CWrenBindSingleton<CScene>::s_pInstance;
	if (!pRegistry || !pScene || !m_pRenderer)
	{
		return false;
	}

	if (pRoot->m_WorldAnchorEntityID == 0)
	{
		if (pRoot->m_WorldAnchorName.IsEmpty())
		{
			return false;
		}

		CEntity entity = pRegistry->FindEntityByName(
			pRoot->m_WorldAnchorName.c_str());
		if (!entity.IsValid())
		{
			return false;
		}

		pRoot->m_WorldAnchorEntityID = entity.GetID();
		pRoot->m_pWorldAnchorRegistry = entity.GetRegistry();
	}

	CCamera* pCamera = pScene->GetMainCamera();
	if (!pCamera)
	{
		return false;
	}

	uint32 hCameraEntity = pScene->GetMainCameraEntity();
	CTransform* pCameraTransform = hCameraEntity != 0
		? pRegistry->GetTransformComponent(hCameraEntity)
		: nullptr;
	if (pCameraTransform)
	{
		pRegistry->UpdateWorldMatrix(hCameraEntity);
		pCamera->SetWorldState(
			pCameraTransform->GetWorldBasis(),
			pCameraTransform->GetWorldPosition());
	}

	Viewport_t viewport = m_pRenderer->GetRendererViewport();
	if (viewport.m_Width > 0.0f && viewport.m_Height > 0.0f)
	{
		pCamera->SetAspect(viewport.m_Width / viewport.m_Height);
	}

	CTransform* pTransform =
		pRegistry->GetTransformComponent(pRoot->m_WorldAnchorEntityID);
	if (!pTransform)
	{
		return false;
	}

	pRegistry->UpdateWorldMatrix(pRoot->m_WorldAnchorEntityID);
	CVector3d worldPosition = pTransform->GetWorldPosition();
	CMatrix4 worldBasis = pTransform->GetWorldBasis();
	CVector4 rotatedOffset = worldBasis * CVector4(
		pRoot->m_WorldAnchorOffset.m_X,
		pRoot->m_WorldAnchorOffset.m_Y,
		pRoot->m_WorldAnchorOffset.m_Z,
		0.0f);
	worldPosition.m_X += rotatedOffset.m_X;
	worldPosition.m_Y += rotatedOffset.m_Y;
	worldPosition.m_Z += rotatedOffset.m_Z;
	CVector3d cameraPosition = pCamera->GetWorldPosition();
	CVector3 relativePosition = CVector3(
		float32(worldPosition.m_X - cameraPosition.m_X),
		float32(worldPosition.m_Y - cameraPosition.m_Y),
		float32(worldPosition.m_Z - cameraPosition.m_Z));
	CVector4 clip = pCamera->GetViewProjectionMatrix() * CVector4(
		relativePosition.m_X,
		relativePosition.m_Y,
		relativePosition.m_Z,
		1.0f);
	if (clip.m_W <= 0.0f)
	{
		return false;
	}

	float32 ndcX = clip.m_X / clip.m_W;
	float32 ndcY = clip.m_Y / clip.m_W;
	outNdcZ = clip.m_Z / clip.m_W;
	if (outNdcZ < -1.0f || outNdcZ > 1.0f)
	{
		return false;
	}

	float32 scale = m_Scale > 0.0f ? m_Scale : 1.0f;
	outUiX = ((ndcX * 0.5f + 0.5f) * viewport.m_Width - m_OffsetX) / scale;
	outUiY = ((ndcY * 0.5f + 0.5f) * viewport.m_Height - m_OffsetY) / scale;
	outViewDepth = clip.m_W;
	outFovY = pCamera->GetFOV();

	return true;
}

void CUIManager::ShiftWidgetRect(
	CWidget* pWidget,
	float32 deltaX,
	float32 deltaY)
{
	if (!pWidget)
	{
		return;
	}

	pWidget->m_RectX += deltaX;
	pWidget->m_RectY += deltaY;
	for (int32 i = 0; i < pWidget->m_Children.Count(); i++)
	{
		ShiftWidgetRect(pWidget->m_Children.Get(i), deltaX, deltaY);
	}
}

bool CUIManager::IsWorldAnchoredRoot(CWidget* pWidget)
{
	if (!pWidget)
	{
		return false;
	}

	CWidget* pRoot = pWidget;
	while (pRoot->m_pParent)
	{
		pRoot = pRoot->m_pParent;
	}

	return pRoot->IsWorldAnchored();
}

void CUIManager::DrawWidget(
	CWidget* pWidget,
	const WidgetRect_t& clipRect,
	bool hasClip,
	int32 clipDepth)
{
	if (!pWidget || !pWidget->GetVisible() || !m_pRenderer)
	{
		return;
	}

	pWidget->Draw(*m_pRenderer);
	WidgetRect_t childClip = clipRect;
	bool childHasClip = hasClip;
	int32 childDepth = clipDepth;
	bool clipChanged = false;
	if (pWidget->IsClipChildren() && clipDepth < s_MaxClipDepth)
	{
		WidgetRect_t rect;
		rect.m_X = pWidget->m_RectX;
		rect.m_Y = pWidget->m_RectY;
		rect.m_Width = pWidget->m_RectWidth;
		rect.m_Height = pWidget->m_RectHeight;
		childClip = hasClip ? IntersectRect(clipRect, rect) : rect;
		childHasClip = true;
		childDepth = clipDepth + 1;
		clipChanged = true;
		m_pRenderer->SetClipRect(
			int32(childClip.m_X),
			int32(childClip.m_Y),
			int32(childClip.m_X + childClip.m_Width),
			int32(childClip.m_Y + childClip.m_Height));
	}

	for (int32 i = 0; i < pWidget->m_Children.Count(); i++)
	{
		DrawWidget(pWidget->m_Children.Get(i), childClip, childHasClip, childDepth);
	}

	if (clipChanged)
	{
		if (hasClip)
		{
			m_pRenderer->SetClipRect(
				int32(clipRect.m_X),
				int32(clipRect.m_Y),
				int32(clipRect.m_X + clipRect.m_Width),
				int32(clipRect.m_Y + clipRect.m_Height));
		}
		else
		{
			m_pRenderer->ResetClipRect();
		}
	}
}

bool CUIManager::IsChainVisibleAndEnabled(CWidget* pWidget)
{
	for (CWidget* pCurrent = pWidget; pCurrent; pCurrent = pCurrent->m_pParent)
	{
		if (!pCurrent->GetVisible() || !pCurrent->GetEnabled())
		{
			return false;
		}
	}

	return pWidget != nullptr && !IsWorldAnchoredRoot(pWidget);
}

bool CUIManager::IsFocusEligible(CWidget* pWidget)
{
	return pWidget && pWidget->IsFocusable() &&
		IsChainVisibleAndEnabled(pWidget);
}

void CUIManager::CollectFocusCandidates(
	CWidget* pWidget,
	CUtlVector<CWidget*>& candidates)
{
	if (!pWidget || !pWidget->GetVisible() || !pWidget->GetEnabled())
	{
		return;
	}

	if (!pWidget->m_pParent && pWidget->IsWorldAnchored())
	{
		return;
	}

	if (pWidget->IsFocusable())
	{
		candidates.AddToTail(pWidget);
	}

	for (int32 i = 0; i < pWidget->m_Children.Count(); i++)
	{
		CollectFocusCandidates(pWidget->m_Children.Get(i), candidates);
	}
}

void CUIManager::RebuildFocusCandidates()
{
	m_FocusCandidates.RemoveAll();
	LayoutEntry_t* pTop = GetTopLayoutSlot();
	if (pTop && pTop->m_pRoot.Get())
	{
		CollectFocusCandidates(pTop->m_pRoot.Get(), m_FocusCandidates);
	}

	m_CandidatesDirty = false;
}

void CUIManager::ClearActivatedLatches()
{
	for (int32 i = 0; i < m_LayoutCount; i++)
	{
		ClearActivatedInTree(m_Layouts[i].m_pRoot.Get());
	}
}

void CUIManager::ClearActivatedInTree(CWidget* pWidget)
{
	if (!pWidget)
	{
		return;
	}

	CButtonWidget* pButton = AsButton(pWidget);
	if (pButton)
	{
		pButton->SetWasActivatedState(false);
	}

	for (int32 i = 0; i < pWidget->m_Children.Count(); i++)
	{
		ClearActivatedInTree(pWidget->m_Children.Get(i));
	}
}

void CUIManager::ClearHover()
{
	if (m_pHoveredWidget.IsValid())
	{
		m_pHoveredWidget.Get()->SetHoveredState(false);
		m_pHoveredWidget.Reset();
	}
}

void CUIManager::ClearPointerCapture()
{
	if (m_pPointerPressedButton.IsValid())
	{
		m_pPointerPressedButton.Get()->SetPressedState(false);
		m_pPointerPressedButton.Reset();
	}

	m_pCaptureWidget.Reset();
	m_PointerPressButton = -1;
}

CWidget* CUIManager::HitTestWidget(
	CWidget* pWidget,
	float32 x,
	float32 y,
	bool hasClip,
	const WidgetRect_t& clip)
{
	if (!pWidget || !pWidget->GetVisible() || !pWidget->GetEnabled() ||
		pWidget->IsIgnorePointer())
	{
		return nullptr;
	}

	if (!pWidget->m_pParent && pWidget->IsWorldAnchored())
	{
		return nullptr;
	}

	WidgetRect_t childClip = clip;
	bool childHasClip = hasClip;
	if (pWidget->IsClipChildren())
	{
		WidgetRect_t rect;
		rect.m_X = pWidget->m_RectX;
		rect.m_Y = pWidget->m_RectY;
		rect.m_Width = pWidget->m_RectWidth;
		rect.m_Height = pWidget->m_RectHeight;
		childClip = hasClip ? IntersectRect(clip, rect) : rect;
		childHasClip = true;
	}

	for (int32 i = pWidget->m_Children.Count() - 1; i >= 0; i--)
	{
		CWidget* pHit = HitTestWidget(
			pWidget->m_Children.Get(i), x, y, childHasClip, childClip);
		if (pHit)
		{
			return pHit;
		}
	}

	bool isInRect = x >= pWidget->m_RectX &&
		x < pWidget->m_RectX + pWidget->m_RectWidth &&
		y >= pWidget->m_RectY &&
		y < pWidget->m_RectY + pWidget->m_RectHeight;
	bool isInClip = !hasClip ||
		(x >= clip.m_X && x < clip.m_X + clip.m_Width &&
			y >= clip.m_Y && y < clip.m_Y + clip.m_Height);
	if (isInRect && isInClip)
	{
		return pWidget;
	}

	return nullptr;
}

bool CUIManager::IsPointInWidget(CWidget* pWidget, float32 x, float32 y)
{
	if (!pWidget)
	{
		return false;
	}

	bool isInRect = x >= pWidget->m_RectX &&
		x < pWidget->m_RectX + pWidget->m_RectWidth &&
		y >= pWidget->m_RectY &&
		y < pWidget->m_RectY + pWidget->m_RectHeight;
	if (!isInRect)
	{
		return false;
	}

	WidgetRect_t clip;
	clip.m_X = 0.0f;
	clip.m_Y = 0.0f;
	clip.m_Width = 0.0f;
	clip.m_Height = 0.0f;
	bool hasClip = false;
	for (CWidget* pAncestor = pWidget->m_pParent; pAncestor;
		pAncestor = pAncestor->m_pParent)
	{
		if (!pAncestor->IsClipChildren())
		{
			continue;
		}

		WidgetRect_t rect;
		rect.m_X = pAncestor->m_RectX;
		rect.m_Y = pAncestor->m_RectY;
		rect.m_Width = pAncestor->m_RectWidth;
		rect.m_Height = pAncestor->m_RectHeight;
		clip = hasClip ? IntersectRect(clip, rect) : rect;
		hasClip = true;
	}

	return !hasClip ||
		(x >= clip.m_X && x < clip.m_X + clip.m_Width &&
			y >= clip.m_Y && y < clip.m_Y + clip.m_Height);
}

void CUIManager::MoveFocus(FocusDirection_t::Enum direction)
{
	if (m_FocusCandidates.Count() == 0)
	{
		return;
	}

	LayoutEntry_t* pTop = GetTopLayoutSlot();
	if (!pTop || !pTop->m_pFocusedWidget.IsValid())
	{
		SetFocus(m_FocusCandidates[0]);

		return;
	}

	CWidget* pFocused = pTop->m_pFocusedWidget.Get();
	bool isFocusedCandidate = false;
	for (int32 i = 0; i < m_FocusCandidates.Count(); i++)
	{
		if (m_FocusCandidates[i] == pFocused)
		{
			isFocusedCandidate = true;

			break;
		}
	}

	if (!isFocusedCandidate)
	{
		SetFocus(m_FocusCandidates[0]);

		return;
	}

	float32 currentX = pFocused->m_RectX + pFocused->m_RectWidth * 0.5f;
	float32 currentY = pFocused->m_RectY + pFocused->m_RectHeight * 0.5f;
	CWidget* pBest = nullptr;
	float32 bestScore = 0.0f;
	for (int32 i = 0; i < m_FocusCandidates.Count(); i++)
	{
		CWidget* pCandidate = m_FocusCandidates[i];
		if (pCandidate == pFocused)
		{
			continue;
		}

		float32 candidateX =
			pCandidate->m_RectX + pCandidate->m_RectWidth * 0.5f;
		float32 candidateY =
			pCandidate->m_RectY + pCandidate->m_RectHeight * 0.5f;
		float32 primary = 0.0f;
		float32 cross = 0.0f;
		if (direction == FocusDirection_t::Up)
		{
			primary = candidateY - currentY;
			cross = candidateX - currentX;
		}
		else if (direction == FocusDirection_t::Down)
		{
			primary = currentY - candidateY;
			cross = candidateX - currentX;
		}
		else if (direction == FocusDirection_t::Left)
		{
			primary = currentX - candidateX;
			cross = candidateY - currentY;
		}
		else
		{
			primary = candidateX - currentX;
			cross = candidateY - currentY;
		}

		if (primary <= 0.0f)
		{
			continue;
		}

		float32 score = primary + 2.0f * (cross < 0.0f ? -cross : cross);
		if (!pBest || score < bestScore)
		{
			pBest = pCandidate;
			bestScore = score;
		}
	}

	if (pBest)
	{
		SetFocus(pBest);

		return;
	}

	CRef<CWidget> pParentRef = pFocused->GetParent();
	CWidget* pParent = pParentRef.Get();
	if (!pParent)
	{
		return;
	}

	bool wrapToFirst = false;
	bool wrapToLast = false;
	if (pParent->GetLayoutMode() == WidgetLayoutMode_t::Vertical)
	{
		if (direction == FocusDirection_t::Up)
		{
			wrapToLast = true;
		}
		else if (direction == FocusDirection_t::Down)
		{
			wrapToFirst = true;
		}
	}
	else if (pParent->GetLayoutMode() == WidgetLayoutMode_t::Horizontal)
	{
		if (direction == FocusDirection_t::Right)
		{
			wrapToFirst = true;
		}
		else if (direction == FocusDirection_t::Left)
		{
			wrapToLast = true;
		}
	}

	if (wrapToFirst)
	{
		for (int32 i = 0; i < m_FocusCandidates.Count(); i++)
		{
			if (ContainsWidget(pParent, m_FocusCandidates[i]))
			{
				SetFocus(m_FocusCandidates[i]);

				return;
			}
		}
	}
	else if (wrapToLast)
	{
		for (int32 i = m_FocusCandidates.Count() - 1; i >= 0; i--)
		{
			if (ContainsWidget(pParent, m_FocusCandidates[i]))
			{
				SetFocus(m_FocusCandidates[i]);

				return;
			}
		}
	}
}

void CUIManager::CycleFocus(bool isPrevious)
{
	int32 count = m_FocusCandidates.Count();
	if (count == 0)
	{
		return;
	}

	LayoutEntry_t* pTop = GetTopLayoutSlot();
	if (!pTop || !pTop->m_pFocusedWidget.IsValid())
	{
		SetFocus(isPrevious
			? m_FocusCandidates[count - 1]
			: m_FocusCandidates[0]);

		return;
	}

	CWidget* pFocused = pTop->m_pFocusedWidget.Get();
	int32 index = -1;
	for (int32 i = 0; i < count; i++)
	{
		if (m_FocusCandidates[i] == pFocused)
		{
			index = i;

			break;
		}
	}

	if (index < 0)
	{
		SetFocus(isPrevious
			? m_FocusCandidates[count - 1]
			: m_FocusCandidates[0]);

		return;
	}

	int32 next = isPrevious ? index - 1 : index + 1;
	if (next < 0)
	{
		next = count - 1;
	}
	else if (next >= count)
	{
		next = 0;
	}

	SetFocus(m_FocusCandidates[next]);
}

void CUIManager::SyncMouseButtons(IInput& input)
{
	for (int32 i = 0; i < s_MouseButtonCount; i++)
	{
		m_PreviousMouseButtons[i] = input.IsMouseButtonDown(i);
	}
}

CButtonWidget* CUIManager::AsButton(CWidget* pWidget)
{
	if (!pWidget || !pWidget->IsType("CButtonWidget"))
	{
		return nullptr;
	}

	return static_cast<CButtonWidget*>(pWidget);
}
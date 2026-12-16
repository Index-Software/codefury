//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/ui/widgets/Widget.h"
#include "ecs/Entity.h"
#include "ecs/EntityRegistry.h"
#include "renderer/material/Material.h"
#include "renderer/material/MaterialCache.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/UILayoutData.h"
#include "utils/AssetDatabase.h"
#include "utils/Utils.h"
#include "dbg.h"
#include <string.h>

CWidget::CWidget() :
	m_pParent(nullptr),
	m_AnchorMinX(0.0f),
	m_AnchorMinY(0.0f),
	m_AnchorMaxX(0.0f),
	m_AnchorMaxY(0.0f),
	m_OffsetMinX(0.0f),
	m_OffsetMinY(0.0f),
	m_OffsetMaxX(0.0f),
	m_OffsetMaxY(0.0f),
	m_PivotX(0.0f),
	m_PivotY(0.0f),
	m_SizeWidth(0.0f),
	m_SizeHeight(0.0f),
	m_PaddingLeft(0.0f),
	m_PaddingBottom(0.0f),
	m_PaddingRight(0.0f),
	m_PaddingTop(0.0f),
	m_Spacing(0.0f),
	m_RectX(0.0f),
	m_RectY(0.0f),
	m_RectWidth(0.0f),
	m_RectHeight(0.0f),
	m_SizeMode(WidgetSizeMode_t::Reference),
	m_LayoutMode(WidgetLayoutMode_t::None),
	m_LayoutAlign(WidgetAlign_t::Left),
	m_IsVisible(true),
	m_IsEnabled(true),
	m_IsFocusable(false),
	m_IsIgnorePointer(false),
	m_IsClipChildren(false),
	m_IsUseSafeArea(false),
	m_IsFocused(false),
	m_IsHovered(false),
	m_IsLayoutDirty(true),
	m_IsModal(false),
	m_pWorldAnchorRegistry(nullptr),
	m_WorldAnchorOffset(),
	m_WorldAnchorEntityID(0),
	m_WorldHeight(0.0f)
{
}

CWidget::~CWidget()
{
	for (int32 i = 0; i < m_Children.Count(); i++)
	{
		CWidget* pChild = m_Children.Get(i);
		if (pChild)
		{
			pChild->m_pParent = nullptr;
		}
	}
}

bool CWidget::IsType(const char* pTypeName) const
{
	return pTypeName && strcmp(TypeName(), pTypeName) == 0;
}

void CWidget::AddChild(CWidget* pChild)
{
	if (!pChild)
	{
		Error("[CWidget::AddChild] Null child\n");

		return;
	}

	for (CWidget* pAncestor = this; pAncestor; pAncestor = pAncestor->m_pParent)
	{
		if (pAncestor == pChild)
		{
			Error("[CWidget::AddChild] Child would create a cycle\n");

			return;
		}
	}

	if (pChild->m_pParent)
	{
		pChild->m_pParent->RemoveChild(pChild);
	}

	m_Children.Add(pChild);
	pChild->m_pParent = this;
	SetLayoutDirty();
}

void CWidget::RemoveChild(CWidget* pChild)
{
	if (!pChild || pChild->m_pParent != this)
	{
		return;
	}

	pChild->m_pParent = nullptr;
	m_Children.Remove(pChild);
	SetLayoutDirty();
}

void CWidget::RemoveFromParent()
{
	if (m_pParent)
	{
		m_pParent->RemoveChild(this);
	}
}

int32 CWidget::GetChildCount() const
{
	return m_Children.Count();
}

CRef<CWidget> CWidget::GetChild(int32 index)
{
	return CRef<CWidget>(m_Children.Get(index));
}

CRef<CWidget> CWidget::GetParent() const
{
	return CRef<CWidget>(m_pParent);
}

void CWidget::SetVisible(bool isVisible)
{
	m_IsVisible = isVisible;
	SetLayoutDirty();
}

bool CWidget::GetVisible() const
{
	return m_IsVisible;
}

void CWidget::SetEnabled(bool isEnabled)
{
	m_IsEnabled = isEnabled;
	SetLayoutDirty();
}

bool CWidget::GetEnabled() const
{
	return m_IsEnabled;
}

void CWidget::SetFocusable(bool isFocusable)
{
	m_IsFocusable = isFocusable;
	SetLayoutDirty();
}

bool CWidget::IsFocusable() const
{
	return m_IsFocusable;
}

void CWidget::SetIgnorePointer(bool ignore)
{
	m_IsIgnorePointer = ignore;
}

bool CWidget::IsIgnorePointer() const
{
	return m_IsIgnorePointer;
}

void CWidget::SetClipChildren(bool clip)
{
	m_IsClipChildren = clip;
}

bool CWidget::IsClipChildren() const
{
	return m_IsClipChildren;
}

void CWidget::SetUseSafeArea(bool useSafeArea)
{
	m_IsUseSafeArea = useSafeArea;
	SetLayoutDirty();
}

bool CWidget::IsUseSafeArea() const
{
	return m_IsUseSafeArea;
}

void CWidget::SetAnchorMin(float32 x, float32 y)
{
	m_AnchorMinX = x;
	m_AnchorMinY = y;
	SetLayoutDirty();
}

float32 CWidget::GetAnchorMinX() const
{
	return m_AnchorMinX;
}

float32 CWidget::GetAnchorMinY() const
{
	return m_AnchorMinY;
}

void CWidget::SetAnchorMax(float32 x, float32 y)
{
	m_AnchorMaxX = x;
	m_AnchorMaxY = y;
	SetLayoutDirty();
}

float32 CWidget::GetAnchorMaxX() const
{
	return m_AnchorMaxX;
}

float32 CWidget::GetAnchorMaxY() const
{
	return m_AnchorMaxY;
}

void CWidget::SetPivot(float32 x, float32 y)
{
	m_PivotX = x;
	m_PivotY = y;
	SetLayoutDirty();
}

float32 CWidget::GetPivotX() const
{
	return m_PivotX;
}

float32 CWidget::GetPivotY() const
{
	return m_PivotY;
}

void CWidget::SetSize(float32 width, float32 height)
{
	m_SizeWidth = width;
	m_SizeHeight = height;
	SetLayoutDirty();
}

float32 CWidget::GetSizeX() const
{
	return m_SizeWidth;
}

float32 CWidget::GetSizeY() const
{
	return m_SizeHeight;
}

void CWidget::SetSizeMode(WidgetSizeMode_t::Enum mode)
{
	m_SizeMode = mode;
	SetLayoutDirty();
}

WidgetSizeMode_t::Enum CWidget::GetSizeMode() const
{
	return m_SizeMode;
}

void CWidget::SetOffsetMin(float32 x, float32 y)
{
	m_OffsetMinX = x;
	m_OffsetMinY = y;
	SetLayoutDirty();
}

float32 CWidget::GetOffsetMinX() const
{
	return m_OffsetMinX;
}

float32 CWidget::GetOffsetMinY() const
{
	return m_OffsetMinY;
}

void CWidget::SetOffsetMax(float32 x, float32 y)
{
	m_OffsetMaxX = x;
	m_OffsetMaxY = y;
	SetLayoutDirty();
}

float32 CWidget::GetOffsetMaxX() const
{
	return m_OffsetMaxX;
}

float32 CWidget::GetOffsetMaxY() const
{
	return m_OffsetMaxY;
}

float32 CWidget::GetRectX() const
{
	return m_RectX;
}

float32 CWidget::GetRectY() const
{
	return m_RectY;
}

float32 CWidget::GetRectWidth() const
{
	return m_RectWidth;
}

float32 CWidget::GetRectHeight() const
{
	return m_RectHeight;
}

void CWidget::SetLayoutMode(WidgetLayoutMode_t::Enum mode)
{
	m_LayoutMode = mode;
	SetLayoutDirty();
}

WidgetLayoutMode_t::Enum CWidget::GetLayoutMode() const
{
	return m_LayoutMode;
}

void CWidget::SetPadding(
	float32 left,
	float32 bottom,
	float32 right,
	float32 top)
{
	m_PaddingLeft = left;
	m_PaddingBottom = bottom;
	m_PaddingRight = right;
	m_PaddingTop = top;
	SetLayoutDirty();
}

float32 CWidget::GetPaddingLeft() const
{
	return m_PaddingLeft;
}

float32 CWidget::GetPaddingBottom() const
{
	return m_PaddingBottom;
}

float32 CWidget::GetPaddingRight() const
{
	return m_PaddingRight;
}

float32 CWidget::GetPaddingTop() const
{
	return m_PaddingTop;
}

void CWidget::SetSpacing(float32 spacing)
{
	m_Spacing = spacing;
	SetLayoutDirty();
}

float32 CWidget::GetSpacing() const
{
	return m_Spacing;
}

void CWidget::SetLayoutAlign(WidgetAlign_t::Enum align)
{
	m_LayoutAlign = align;
	SetLayoutDirty();
}

WidgetAlign_t::Enum CWidget::GetLayoutAlign() const
{
	return m_LayoutAlign;
}

bool CWidget::IsFocused() const
{
	return m_IsFocused;
}

bool CWidget::IsHovered() const
{
	return m_IsHovered;
}

void CWidget::SetWorldAnchor(CEntity entity, const CVector3& offset)
{
	m_WorldAnchorName = "";
	m_WorldAnchorEntityID = entity.GetID();
	m_pWorldAnchorRegistry = entity.GetRegistry();
	if (!m_pWorldAnchorRegistry && m_WorldAnchorEntityID != 0)
	{
		m_pWorldAnchorRegistry =
			CWrenBindSingleton<CEntityRegistry>::s_pInstance;
	}

	m_WorldAnchorOffset = offset;
	SetLayoutDirty();
}

void CWidget::SetWorldAnchorOffset(const CVector3& offset)
{
	m_WorldAnchorOffset = offset;
	SetLayoutDirty();
}

void CWidget::ClearWorldAnchor()
{
	m_WorldAnchorName = "";
	m_pWorldAnchorRegistry = nullptr;
	m_WorldAnchorOffset = CVector3();
	m_WorldAnchorEntityID = 0;
	SetLayoutDirty();
}

bool CWidget::IsWorldAnchored() const
{
	return m_WorldAnchorEntityID != 0 || !m_WorldAnchorName.IsEmpty();
}

CEntity CWidget::GetWorldAnchorEntity() const
{
	if (m_WorldAnchorEntityID == 0)
	{
		return CEntity();
	}

	CEntityRegistry* pRegistry = m_pWorldAnchorRegistry;
	if (!pRegistry)
	{
		pRegistry = CWrenBindSingleton<CEntityRegistry>::s_pInstance;
	}

	return CEntity(m_WorldAnchorEntityID, pRegistry);
}

CVector3 CWidget::GetWorldAnchorOffset() const
{
	return m_WorldAnchorOffset;
}

void CWidget::SetWorldHeight(float32 height)
{
	m_WorldHeight = height > 0.0f ? height : 0.0f;
	SetLayoutDirty();
}

float32 CWidget::GetWorldHeight() const
{
	return m_WorldHeight;
}

void CWidget::GetDesiredSize(
	CUIRenderer& ui,
	float32& outWidth,
	float32& outHeight) const
{
	if (m_SizeMode == WidgetSizeMode_t::FitContent)
	{
		MeasureContent(ui, outWidth, outHeight);

		return;
	}

	float32 scale = ui.GetScale();
	if (scale <= 0.0f)
	{
		scale = 1.0f;
	}

	if (m_SizeMode == WidgetSizeMode_t::ExactPixels)
	{
		outWidth = m_SizeWidth / scale;
		outHeight = m_SizeHeight / scale;
	}
	else
	{
		outWidth = m_SizeWidth;
		outHeight = m_SizeHeight;
	}
}

void CWidget::MeasureContent(
	CUIRenderer& ui,
	float32& outWidth,
	float32& outHeight) const
{
	float32 scale = ui.GetScale();
	if (scale <= 0.0f)
	{
		scale = 1.0f;
	}

	if (m_SizeMode == WidgetSizeMode_t::ExactPixels)
	{
		outWidth = m_SizeWidth / scale;
		outHeight = m_SizeHeight / scale;
	}
	else
	{
		outWidth = m_SizeWidth;
		outHeight = m_SizeHeight;
	}
}

void CWidget::Draw(CUIRenderer&) const
{
}

void CWidget::SetLayoutDirty()
{
	for (CWidget* pWidget = this;
		pWidget && !pWidget->m_IsLayoutDirty;
		pWidget = pWidget->m_pParent)
	{
		pWidget->m_IsLayoutDirty = true;
	}
}

void CWidget::DrawRectOutline(
	CUIRenderer& ui,
	float32 x,
	float32 y,
	float32 width,
	float32 height,
	const CColor& color,
	float32 outlineWidth)
{
	int32 thickness = int32(outlineWidth + 0.5f);
	if (thickness <= 0)
	{
		return;
	}

	int32 x0 = int32(x);
	int32 y0 = int32(y);
	int32 x1 = int32(x + width);
	int32 y1 = int32(y + height);
	ui.SetDrawColor(color);
	ui.DrawFilledRect(x0, y0, x1, y0 + thickness);
	ui.DrawFilledRect(x0, y1 - thickness, x1, y1);
	ui.DrawFilledRect(x0, y0, x0 + thickness, y1);
	ui.DrawFilledRect(x1 - thickness, y0, x1, y1);
}

void CWidget::SetName(const char* pName)
{
	m_Name = pName ? pName : "";
}

const char* CWidget::GetName() const
{
	return m_Name.c_str();
}

CRef<CWidget> CWidget::FindByName(const char* pName)
{
	if (!pName || !pName[0])
	{
		return CRef<CWidget>();
	}

	if (strcmp(m_Name.c_str(), pName) == 0)
	{
		return CRef<CWidget>(this);
	}

	for (int32 i = 0; i < m_Children.Count(); i++)
	{
		CRef<CWidget> found = m_Children.Get(i)->FindByName(pName);
		if (found.IsValid())
		{
			return found;
		}
	}

	return CRef<CWidget>();
}

bool CWidget::ResolveFontName(CUIRenderer&)
{
	return true;
}

static bool UIBoolValue(const UIValue_t& value, bool& outValue)
{
	if (value.m_Kind != UIValueKind_t::Bool)
	{
		return false;
	}

	outValue = value.m_Bool;

	return true;
}

static bool UIFloatValue(const UIValue_t& value, float32& outValue)
{
	if (value.m_Kind != UIValueKind_t::Float)
	{
		return false;
	}

	outValue = value.m_Floats[0];

	return true;
}

static bool UIVec2Value(
	const UIValue_t& value,
	float32& outX,
	float32& outY)
{
	if (value.m_Kind != UIValueKind_t::Vec2)
	{
		return false;
	}

	outX = value.m_Floats[0];
	outY = value.m_Floats[1];

	return true;
}

static bool UIVec3Value(
	const UIValue_t& value,
	float32& outX,
	float32& outY,
	float32& outZ)
{
	if (value.m_Kind != UIValueKind_t::Vec3)
	{
		return false;
	}

	outX = value.m_Floats[0];
	outY = value.m_Floats[1];
	outZ = value.m_Floats[2];

	return true;
}

static bool UIVec4Value(
	const UIValue_t& value,
	float32& outX,
	float32& outY,
	float32& outZ,
	float32& outW)
{
	if (value.m_Kind != UIValueKind_t::Vec4)
	{
		return false;
	}

	outX = value.m_Floats[0];
	outY = value.m_Floats[1];
	outZ = value.m_Floats[2];
	outW = value.m_Floats[3];

	return true;
}

bool CWidget::ApplyUIProperty(const char* pName, const UIValue_t& value)
{
	if (!pName)
	{
		return false;
	}

	bool boolValue = false;
	float32 floatValue = 0.0f;
	float32 x = 0.0f;
	float32 y = 0.0f;
	float32 z = 0.0f;
	float32 w = 0.0f;
	if (strcmp(pName, "visible") == 0)
	{
		if (!UIBoolValue(value, boolValue))
		{
			return false;
		}

		SetVisible(boolValue);

		return true;
	}

	if (strcmp(pName, "enabled") == 0)
	{
		if (!UIBoolValue(value, boolValue))
		{
			return false;
		}

		SetEnabled(boolValue);

		return true;
	}

	if (strcmp(pName, "focusable") == 0)
	{
		if (!UIBoolValue(value, boolValue))
		{
			return false;
		}

		SetFocusable(boolValue);

		return true;
	}

	if (strcmp(pName, "ignorePointer") == 0)
	{
		if (!UIBoolValue(value, boolValue))
		{
			return false;
		}

		SetIgnorePointer(boolValue);

		return true;
	}

	if (strcmp(pName, "clipChildren") == 0)
	{
		if (!UIBoolValue(value, boolValue))
		{
			return false;
		}

		SetClipChildren(boolValue);

		return true;
	}

	if (strcmp(pName, "useSafeArea") == 0)
	{
		if (!UIBoolValue(value, boolValue))
		{
			return false;
		}

		SetUseSafeArea(boolValue);

		return true;
	}

	if (strcmp(pName, "anchorMin") == 0)
	{
		if (!UIVec2Value(value, x, y))
		{
			return false;
		}

		SetAnchorMin(x, y);

		return true;
	}

	if (strcmp(pName, "anchorMax") == 0)
	{
		if (!UIVec2Value(value, x, y))
		{
			return false;
		}

		SetAnchorMax(x, y);

		return true;
	}

	if (strcmp(pName, "pivot") == 0)
	{
		if (!UIVec2Value(value, x, y))
		{
			return false;
		}

		SetPivot(x, y);

		return true;
	}

	if (strcmp(pName, "size") == 0)
	{
		if (!UIVec2Value(value, x, y))
		{
			return false;
		}

		SetSize(x, y);

		return true;
	}

	if (strcmp(pName, "offsetMin") == 0)
	{
		if (!UIVec2Value(value, x, y))
		{
			return false;
		}

		SetOffsetMin(x, y);

		return true;
	}

	if (strcmp(pName, "offsetMax") == 0)
	{
		if (!UIVec2Value(value, x, y))
		{
			return false;
		}

		SetOffsetMax(x, y);

		return true;
	}

	if (strcmp(pName, "padding") == 0)
	{
		if (!UIVec4Value(value, x, y, z, w))
		{
			return false;
		}

		SetPadding(x, y, z, w);

		return true;
	}

	if (strcmp(pName, "spacing") == 0)
	{
		if (!UIFloatValue(value, floatValue))
		{
			return false;
		}

		SetSpacing(floatValue);

		return true;
	}

	if (strcmp(pName, "sizeMode") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Int32 ||
			value.m_Int < 0 ||
			value.m_Int >= int32(WidgetSizeMode_t::Count))
		{
			return false;
		}

		SetSizeMode(WidgetSizeMode_t::Enum(value.m_Int));

		return true;
	}

	if (strcmp(pName, "layoutMode") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Int32 ||
			value.m_Int < 0 ||
			value.m_Int >= int32(WidgetLayoutMode_t::Count))
		{
			return false;
		}

		SetLayoutMode(WidgetLayoutMode_t::Enum(value.m_Int));

		return true;
	}

	if (strcmp(pName, "layoutAlign") == 0)
	{
		if (value.m_Kind != UIValueKind_t::Int32 ||
			value.m_Int < 0 ||
			value.m_Int >= int32(WidgetAlign_t::Count))
		{
			return false;
		}

		SetLayoutAlign(WidgetAlign_t::Enum(value.m_Int));

		return true;
	}

	if (strcmp(pName, "worldAnchorEntity") == 0)
	{
		if (value.m_Kind != UIValueKind_t::String)
		{
			return false;
		}

		m_WorldAnchorName = value.m_String;
		m_pWorldAnchorRegistry = nullptr;
		m_WorldAnchorEntityID = 0;
		SetLayoutDirty();

		return true;
	}

	if (strcmp(pName, "worldAnchorOffset") == 0)
	{
		if (!UIVec3Value(value, x, y, z))
		{
			return false;
		}

		SetWorldAnchorOffset(CVector3(x, y, z));

		return true;
	}

	if (strcmp(pName, "worldHeight") == 0)
	{
		if (!UIFloatValue(value, floatValue))
		{
			return false;
		}

		SetWorldHeight(floatValue);

		return true;
	}

	return false;
}

bool CWidget::ResolveUIMaterial(
	const UIValue_t& value,
	CRef<CMaterial>& outMaterial)
{
	outMaterial.Reset();
	if (value.m_Kind == UIValueKind_t::String)
	{
		if (value.m_String.IsEmpty())
		{
			return true;
		}

		IRenderer* pRenderer =
			CWrenBindSingleton<IRenderer>::s_pInstance;
		if (!pRenderer)
		{
			Error("[CWidget] field \"material\": no renderer\n");

			return false;
		}

		outMaterial = CMaterialCache::LoadFromFile(
			pRenderer,
			value.m_String.c_str());

		return outMaterial.IsValid();
	}

	if (value.m_Kind == UIValueKind_t::Guid)
	{
		if (!value.m_GUID.IsValid())
		{
			return true;
		}

		const AssetEntry_t* pEntry =
			CAssetDatabase::FindByGUID(value.m_GUID);
		if (!pEntry)
		{
			char guidBuffer[33];
			value.m_GUID.WriteHex(guidBuffer);
			Error(
				"[CWidget] field \"material\": unknown "
				"asset guid %s\n",
				guidBuffer);

			return false;
		}

		if (pEntry->m_Type != AssetType_t::Material)
		{
			Error(
				"[CWidget] field \"material\": asset %s "
				"is not a material\n",
				pEntry->m_Path.c_str());

			return false;
		}

		IRenderer* pRenderer =
			CWrenBindSingleton<IRenderer>::s_pInstance;
		if (!pRenderer)
		{
			Error("[CWidget] field \"material\": no renderer\n");

			return false;
		}

		outMaterial = CMaterialCache::LoadFromFile(
			pRenderer,
			pEntry->m_Path.c_str());

		return outMaterial.IsValid();
	}

	Error("[CWidget] field \"material\": expected a path or guid\n");

	return false;
}

struct UIWidgetRegistration_t
{
	const char* m_TypeName;
	UIWidgetFactory_t m_Factory;

	UIWidgetRegistration_t() :
		m_TypeName(nullptr),
		m_Factory(nullptr)
	{
	}
};

static CUtlVector<UIWidgetRegistration_t>& WidgetRegistry()
{
	static CUtlVector<UIWidgetRegistration_t> s_WidgetRegistry;

	return s_WidgetRegistry;
}

void CUIWidgetRegistry::Register(
	const char* pTypeName,
	UIWidgetFactory_t pFactory)
{
	if (!pTypeName || !pFactory)
	{
		Error("[CUIWidgetRegistry] field \"type\": null widget type or factory\n");

		return;
	}

	CUtlVector<UIWidgetRegistration_t>& registry = WidgetRegistry();
	for (int32 i = 0; i < registry.Count(); i++)
	{
		if (strcmp(registry[i].m_TypeName, pTypeName) == 0)
		{
			Error(
				"[CUIWidgetRegistry] field \"type\": "
				"duplicate widget type '%s'\n",
				pTypeName);

			return;
		}
	}

	UIWidgetRegistration_t registration;
	registration.m_TypeName = pTypeName;
	registration.m_Factory = pFactory;
	registry.AddToTail(registration);
}

CRef<CWidget> CUIWidgetRegistry::Create(const char* pTypeName)
{
	if (!pTypeName)
	{
		return CRef<CWidget>();
	}

	CUtlVector<UIWidgetRegistration_t>& registry = WidgetRegistry();
	for (int32 i = 0; i < registry.Count(); i++)
	{
		if (strcmp(registry[i].m_TypeName, pTypeName) == 0)
		{
			return registry[i].m_Factory();
		}
	}

	return CRef<CWidget>();
}

UI_REGISTER_WIDGET(CWidget);
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef UI_RENDERER_H
#define UI_RENDERER_H

#pragma once

#include "renderer/Renderer.h"
#include "renderer/text/Font.h"
#include "renderer/ui/UIBatch.h"
#include "utils/RefCounted.h"

class CTextRenderer;
class CMaterial;
class CMatrix4;
class CShader;

class CUIRenderer
{
public:
	CUIRenderer();
	~CUIRenderer();

	bool Init(IRenderer& renderer);
	void Shutdown();

	Viewport_t GetRendererViewport() const;
	uint32 GetViewportWidth() const;
	uint32 GetViewportHeight() const;

	void SetSpaceTransform(
		float32 scale,
		float32 offsetX,
		float32 offsetY);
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

	void SetDrawColor(const CColor& color);
	CColor GetDrawColor() const;
	void SetMaterial(CMaterial* pMaterial);

	void SetClipRect(
		int32 x0,
		int32 y0,
		int32 x1,
		int32 y1);
	void ResetClipRect();

	CFontHandle LoadFont(
		const char* pName,
		const char* pAtlasFilename,
		const char* pMetricsFilename);
	bool SetFont(CFontHandle hFont);
	bool SetFontByName(
		const char* pName);
	void SetDefaultFont(
		CFontHandle hFont);
	CFontHandle GetCurrentFont() const;
	CFontHandle GetDefaultFont() const;
	CFontHandle GetFontByName(const char* pName) const;

	void SetFontSize(
		float32 size);
	float32 GetFontSize() const;
	float32 GetBaseFontSize() const;
	float32 GetTextAscent() const;
	float32 GetTextDescent() const;

	void SetTextSoftness(
		float32 softness);
	float32 GetTextSoftness() const;
	void SetLetterSpacing(
		float32 spacing);
	float32 GetLetterSpacing() const;
	void SetLineSpacing(
		float32 spacing);
	float32 GetLineSpacing() const;

	float32 MeasureTextWidth(
		const char* pText) const;
	float32 MeasureTextHeight(
		const char* pText) const;

	void DrawFilledRect(int32 x0, int32 y0, int32 x1, int32 y1);
	void DrawTexturedRect(
		CMaterial* pMaterial,
		int32 x0,
		int32 y0,
		int32 x1,
		int32 y1);
	void DrawText(const char* pText, float32 x, float32 y);
	void DrawTextOutline(
		const char* pText,
		float32 x,
		float32 y,
		const CColor& outlineColor,
		float32 outlineWidth);

	void SetWorldAnchorDepth(float32 ndcZ);
	void ClearWorldAnchorDepth();
	void SetTextScale(float32 scale);
	float32 GetTextScale() const
	{
		return m_TextScale;
	}

	void BeginFrame(const CMatrix4& projection);
	void EndFrame();
private:
	CUIBatch m_Batch;
	IRenderer* m_pRenderer;
	CTextRenderer* m_pTextRenderer;
	CRef<CMaterial> m_pDefaultMaterial;
	CRef<CShader> m_pUnlitShader;
	float32 m_Scale;
	float32 m_OffsetX;
	float32 m_OffsetY;
	float32 m_WorldAnchorZ;
	float32 m_TextScale;
};

#endif // UI_RENDERER_H
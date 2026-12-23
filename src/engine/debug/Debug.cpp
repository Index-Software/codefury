//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Debug.h"
#include "config/ConfigVar.h"
#include "utils/Color.h"
#include "utils/Time.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/widgets/UIManager.h"
#include <stdio.h>

static CConfigVar s_clShowFPS("cl_showfps", true, ConfigVarArchive);

static CColor GetFPSColor(float32 fps)
{
	if (fps >= 50.0f)
	{
		return CColor::Green;
	}

	if (fps >= 25.0f)
	{
		return CColor(1.0f, 1.0f, 0.0f);
	}

	return CColor::Red;
}

CDebug::CDebug(CUIRenderer* pRenderer, CUIManager* pManager) :
	m_pRenderer(pRenderer),
	m_pUIManager(pManager),
	m_LastFPS(0.0),
	m_SumFPS(0.0),
	m_LastFrameTime(0.0),
	m_SumFrameTime(0.0),
	m_FPS(0.0f),
	m_FPSAverage(0.0f),
	m_FrameTime(0.0f),
	m_FrameTimeAverage(16.67f),
	m_FPSSampleCount(0),
	m_FrameTimeSampleCount(0)
{
	Set(this);
}

CDebug::~CDebug()
{
}

bool CDebug::Init()
{
	m_LastFPS = CTime::GetTime();
	m_LastFrameTime = CTime::GetTime();

	return true;
}

void CDebug::Update()
{
	if (!IsEnabled())
	{
		return;
	}

	float64 currentTime = CTime::GetTime();

	if (m_LastFrameTime > 0.0)
	{
		m_FrameTime = static_cast<float32>(
			(currentTime - m_LastFrameTime) * 1000.0);
		m_SumFrameTime += m_FrameTime;
		m_FrameTimeSampleCount++;

		m_FPS = (m_FrameTime > 0.0f) ? (1000.0f / m_FrameTime) : 0.0f;

		m_SumFPS += m_FPS;
		m_FPSSampleCount++;
	}
	m_LastFrameTime = currentTime;

	if (currentTime - m_LastFPS >= 1.0)
	{
		if (m_FrameTimeSampleCount > 0)
		{
			m_FrameTimeAverage = static_cast<float32>(
				m_SumFrameTime / static_cast<float64>(m_FrameTimeSampleCount));

			m_FPSAverage = static_cast<float32>(
				static_cast<float64>(
					m_FrameTimeSampleCount) / (currentTime - m_LastFPS));
		}
		else
		{
			m_FrameTimeAverage = 0.0f;
			m_FPSAverage = 0.0f;
		}

		m_SumFrameTime = 0.0;
		m_FrameTimeSampleCount = 0;
		m_SumFPS = 0.0;
		m_FPSSampleCount = 0;
		m_LastFPS = currentTime;
	}
}

void CDebug::Render()
{
	if (!IsEnabled() || !m_pRenderer || !m_pUIManager)
	{
		return;
	}

	char buf[64];
	sprintf(buf, "FPS: %.0f (%.2f ms)", m_FPSAverage, m_FrameTimeAverage);

	m_pUIManager->BeginUIFrame(*m_pRenderer);

	const CColor drawColor = m_pRenderer->GetDrawColor();
	const float32 fontSize = m_pRenderer->GetFontSize();
	const CFontHandle hFont = m_pRenderer->GetCurrentFont();
	m_pRenderer->SetFontByName("mono");
	m_pRenderer->SetFontSize(16.0f);
	m_pRenderer->SetDrawColor(GetFPSColor(m_FPSAverage));
	const float32 ascent = m_pRenderer->GetTextAscent();
	const WidgetRect_t expandedRect = m_pUIManager->GetExpandedRect();
	m_pRenderer->DrawTextOutline(
		buf,
		expandedRect.m_X + 12.0f,
		expandedRect.m_Y + expandedRect.m_Height - 12.0f - ascent,
		CColor::Black,
		1.0f / 16.0f);
	m_pRenderer->SetFontSize(fontSize);

	m_pUIManager->EndUIFrame(*m_pRenderer);
	m_pRenderer->SetFont(hFont);
	m_pRenderer->SetDrawColor(drawColor);
}

void CDebug::SetEnabled(bool enabled)
{
	s_clShowFPS.SetBool(enabled);
}

bool CDebug::IsEnabled() const
{
	return s_clShowFPS.GetBool();
}
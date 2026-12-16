//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef DEBUG_H
#define DEBUG_H

#pragma once

#include "WrenBind.h"

class CUIRenderer;
class CUIManager;

class CDebug : public CWrenBindSingleton<CDebug>
{
	WREN_SINGLETON_DECL()
public:
	CDebug(CUIRenderer* pRenderer, CUIManager* pManager);
	~CDebug();

	bool Init();
	void Update();
	void Render();

	void SetEnabled(bool enabled) WREN_BIND_SINGLETON("setEnabled(_)", s_pDebug);
	bool IsEnabled() const WREN_BIND_SINGLETON("isEnabled()", s_pDebug);
private:
	CUIRenderer* m_pRenderer;
	CUIManager* m_pUIManager;

	float64 m_LastFPS;
	float64 m_SumFPS;
	float64 m_LastFrameTime;
	float64 m_SumFrameTime;

	float32 m_FPS;
	float32 m_FPSAverage;
	float32 m_FrameTime;
	float32 m_FrameTimeAverage;

	int32 m_FPSSampleCount;
	int32 m_FrameTimeSampleCount;
};

#endif // DEBUG_H
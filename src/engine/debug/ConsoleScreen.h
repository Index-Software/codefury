//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CONSOLESCREEN_H
#define CONSOLESCREEN_H

#pragma once

#include "platform.h"

class CUIRenderer;
class CUIManager;
class IInput;
struct ConsoleLine_t;
struct TextEvent_t;

class CConsoleScreen
{
public:
	CConsoleScreen();

	void Update(IInput& input);
	void Render(CUIRenderer& ui, CUIManager& manager);
	bool IsOpen() const
	{
		return m_IsOpen;
	}
private:
	static const int32 s_MaxInputLength = 128;
	static const int32 s_MaxHistory = 32;
	static const int32 s_MaxMatches = 8;

	void FindMatches();
	void SetInput(const char* pText);
	void InsertCharacter(char character);
	void RemoveCharacter(int32 index);
	void Submit();
	void BrowseHistory(int32 step);
	void Complete();
	void HandleEvent(const TextEvent_t& event);

	void DrawLine(
		CUIRenderer& ui,
		CUIManager& manager,
		const ConsoleLine_t& line,
		float32 y) const;
	void RenderOverlay(CUIRenderer& ui, CUIManager& manager) const;
	void RenderPanel(CUIRenderer& ui, CUIManager& manager);

	char m_History[s_MaxHistory][s_MaxInputLength];
	char m_Input[s_MaxInputLength];
	const char* m_pMatches[s_MaxMatches];
	int32 m_InputLength;
	int32 m_Cursor;
	int32 m_HistoryCount;
	int32 m_HistoryIndex;
	int32 m_MatchCount;
	int32 m_MatchIndex;
	int32 m_Scroll;
	bool m_IsOpen;
	bool m_IsMouseCapturedBeforeOpen;
};

#endif // CONSOLESCREEN_H
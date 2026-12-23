//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ConsoleScreen.h"
#include "Maths.h"
#include "config/ConCommand.h"
#include "config/ConfigVar.h"
#include "config/Console.h"
#include "config/ConsoleLog.h"
#include "input/Input.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/widgets/UIManager.h"
#include "utils/Color.h"
#include "dbg.h"
#include <stdio.h>
#include <string.h>

static const int32 s_KeyEscape = 256;
static const int32 s_KeyEnter = 257;
static const int32 s_KeyTab = 258;
static const int32 s_KeyBackspace = 259;
static const int32 s_KeyDelete = 261;
static const int32 s_KeyRight = 262;
static const int32 s_KeyLeft = 263;
static const int32 s_KeyDown = 264;
static const int32 s_KeyUp = 265;
static const int32 s_KeyPageUp = 266;
static const int32 s_KeyPageDown = 267;
static const int32 s_KeyHome = 268;
static const int32 s_KeyEnd = 269;
static const int32 s_KeyKeypadEnter = 335;
static const int32 s_KeyGraveAccent = 96;

static const int32 s_OverlayRows = 12;
static const int32 s_ScrollRows = 4;
static const float32 s_FontSize = 16.0f;
static const float32 s_RowHeight = 20.0f;
static const float32 s_Margin = 12.0f;
static const float32 s_ShadowOffset = 1.0f;
static const float32 s_OverlayTop = 44.0f;

static const CColor s_TextColor(0.867f, 0.867f, 0.867f);
static const CColor s_WarningColor(1.0f, 0.85f, 0.3f);
static const CColor s_ErrorColor(1.0f, 0.4f, 0.4f);
static const CColor s_MatchColor(0.6f, 0.8f, 1.0f);
static const CColor s_PanelColor(0.0f, 0.0f, 0.0f);

static CConfigVar s_conEnable(
	"con_enable",
	true,
	ConfigVarArchive,
	"Allow the console to be activated");
static CConfigVar s_conOverlay(
	"con_overlay",
	false,
	ConfigVarArchive,
	"Show recent console messages on screen");

CConsoleScreen::CConsoleScreen() :
	m_InputLength(0),
	m_Cursor(0),
	m_HistoryCount(0),
	m_HistoryIndex(0),
	m_MatchCount(0),
	m_MatchIndex(-1),
	m_Scroll(0),
	m_IsOpen(false),
	m_IsMouseCapturedBeforeOpen(false)
{
	memset(m_pMatches, 0, sizeof(m_pMatches));
	memset(m_Input, 0, sizeof(m_Input));
	memset(m_History, 0, sizeof(m_History));
}

void CConsoleScreen::Update(IInput& input)
{
	if (!s_conEnable.GetBool())
	{
		if (m_IsOpen)
		{
			m_IsOpen = false;
			input.SetMouseCaptured(m_IsMouseCapturedBeforeOpen);
			input.DiscardInput();
		}

		return;
	}

	const bool wasOpen = m_IsOpen;
	int32 pendingToggleChars = 0;
	bool toggledGraveByKey = false;
	bool toggledEscapeByKey = false;
	for (int32 i = 0; i < input.GetKeyEventCount(); i++)
	{
		if (!input.WasKeyEventPressed(i))
		{
			continue;
		}

		const int32 key = input.GetKeyEventKey(i);
		if (key == s_KeyGraveAccent)
		{
			m_IsOpen = !m_IsOpen;
			m_Scroll = 0;
			SetInput("");
			toggledGraveByKey = true;
			pendingToggleChars++;
		}
		else if (key == s_KeyEscape)
		{
			m_IsOpen = !m_IsOpen;
			m_Scroll = 0;
			SetInput("");
			toggledEscapeByKey = true;
		}
	}

	for (int32 i = 0; i < input.GetTextEventCount(); i++)
	{
		const TextEvent_t event = input.GetTextEvent(i);
		const bool isToggle =
			(event.m_Key == s_KeyGraveAccent && !toggledGraveByKey)
			|| (m_IsOpen && event.m_Key == s_KeyEscape
				&& !toggledEscapeByKey);
		if (isToggle)
		{
			if (!event.m_IsRepeat)
			{
				m_IsOpen = !m_IsOpen;
				m_Scroll = 0;
				SetInput("");
			}

			if (event.m_Key == s_KeyGraveAccent)
			{
				pendingToggleChars++;
			}

			continue;
		}

		if (pendingToggleChars > 0 && event.m_Codepoint != 0)
		{
			pendingToggleChars--;

			continue;
		}

		if (m_IsOpen)
		{
			HandleEvent(event);
		}
	}

	if (m_IsOpen && !wasOpen)
	{
		m_IsMouseCapturedBeforeOpen = input.GetMouseCaptured();
		input.SetMouseCaptured(false);
	}
	else if (!m_IsOpen && wasOpen)
	{
		input.SetMouseCaptured(m_IsMouseCapturedBeforeOpen);
	}
	else if (m_IsOpen && input.GetMouseCaptured())
	{
		input.SetMouseCaptured(false);
	}

	if (m_IsOpen || wasOpen)
	{
		input.DiscardInput();
	}
}

void CConsoleScreen::Render(CUIRenderer& ui, CUIManager& manager)
{
	if (!m_IsOpen && !s_conOverlay.GetBool())
	{
		return;
	}

	const CColor drawColor = ui.GetDrawColor();
	const CFontHandle hFont = ui.GetCurrentFont();
	const float32 letterSpacing = ui.GetLetterSpacing();
	const float32 fontSize = ui.GetFontSize();
	ui.SetFontSize(s_FontSize);
	ui.SetLetterSpacing(0.0f);
	manager.BeginUIFrame(ui);
	ui.SetFontByName("mono");

	if (m_IsOpen)
	{
		RenderPanel(ui, manager);
	}
	else
	{
		RenderOverlay(ui, manager);
	}

	manager.EndUIFrame(ui);
	ui.SetFont(hFont);
	ui.SetLetterSpacing(letterSpacing);
	ui.SetFontSize(fontSize);
	ui.SetDrawColor(drawColor);
}

void CConsoleScreen::FindMatches()
{
	m_MatchCount = 0;
	m_MatchIndex = -1;
	if (m_InputLength == 0 || strchr(m_Input, ' '))
	{
		return;
	}

	const CConCommand* pCommand = CConCommand::GetFirst();
	const CConfigVar* pVar = CConfigVar::GetFirst();
	while (pCommand || pVar)
	{
		const char* pName;
		if (pCommand)
		{
			pName = pCommand->GetName();
			pCommand = pCommand->GetNext();
		}
		else
		{
			pName = pVar->GetName();
			pVar = pVar->GetNext();
		}

		if (strncmp(pName, m_Input, m_InputLength) != 0)
		{
			continue;
		}

		int32 index = m_MatchCount;
		while (index > 0 && strcmp(pName, m_pMatches[index - 1]) < 0)
		{
			index--;
		}

		if (index == s_MaxMatches)
		{
			continue;
		}

		if (m_MatchCount < s_MaxMatches)
		{
			m_MatchCount++;
		}

		for (int32 i = m_MatchCount - 1; i > index; i--)
		{
			m_pMatches[i] = m_pMatches[i - 1];
		}

		m_pMatches[index] = pName;
	}
}

void CConsoleScreen::SetInput(const char* pText)
{
	snprintf(m_Input, sizeof(m_Input), "%s", pText);
	m_InputLength = int32(strlen(m_Input));
	m_Cursor = m_InputLength;
	FindMatches();
}

void CConsoleScreen::InsertCharacter(char character)
{
	if (m_InputLength >= s_MaxInputLength - 1)
	{
		return;
	}

	memmove(
		m_Input + m_Cursor + 1,
		m_Input + m_Cursor,
		m_InputLength - m_Cursor + 1);
	m_Input[m_Cursor] = character;
	m_InputLength++;
	m_Cursor++;
	FindMatches();
}

void CConsoleScreen::RemoveCharacter(int32 index)
{
	if (index < 0 || index >= m_InputLength)
	{
		return;
	}

	memmove(m_Input + index, m_Input + index + 1, m_InputLength - index);
	m_InputLength--;
	m_Cursor = index;
	FindMatches();
}

void CConsoleScreen::Submit()
{
	if (m_InputLength == 0)
	{
		return;
	}

	if (m_HistoryCount == 0
		|| strcmp(m_History[m_HistoryCount - 1], m_Input) != 0)
	{
		if (m_HistoryCount == s_MaxHistory)
		{
			memmove(
				m_History[0],
				m_History[1],
				sizeof(m_History) - sizeof(m_History[0]));
			m_HistoryCount--;
		}

		memcpy(m_History[m_HistoryCount], m_Input, sizeof(m_Input));
		m_HistoryCount++;
	}

	m_HistoryIndex = m_HistoryCount;
	m_Scroll = 0;
	Msg("] %s\n", m_Input);
	CConsole::Execute(m_Input);
	SetInput("");
}

void CConsoleScreen::BrowseHistory(int32 step)
{
	const int32 index = m_HistoryIndex + step;
	if (index < 0 || index > m_HistoryCount)
	{
		return;
	}

	m_HistoryIndex = index;
	SetInput(index < m_HistoryCount ? m_History[index] : "");
}

void CConsoleScreen::Complete()
{
	if (m_MatchCount == 0)
	{
		return;
	}

	// The matches stay those of the typed prefix while Tab cycles them
	m_MatchIndex = (m_MatchIndex + 1) % m_MatchCount;
	snprintf(m_Input, sizeof(m_Input), "%s", m_pMatches[m_MatchIndex]);
	m_InputLength = int32(strlen(m_Input));
	m_Cursor = m_InputLength;
}

void CConsoleScreen::HandleEvent(const TextEvent_t& event)
{
	if (event.m_Codepoint >= 32 && event.m_Codepoint < 127)
	{
		InsertCharacter(char(event.m_Codepoint));

		return;
	}

	switch (event.m_Key)
	{
	case s_KeyEnter:
	case s_KeyKeypadEnter:
		if (!event.m_IsRepeat)
		{
			Submit();
		}

		break;
	case s_KeyTab:
		Complete();

		break;
	case s_KeyBackspace:
		RemoveCharacter(m_Cursor - 1);

		break;
	case s_KeyDelete:
		RemoveCharacter(m_Cursor);

		break;
	case s_KeyLeft:
		m_Cursor -= m_Cursor > 0 ? 1 : 0;

		break;
	case s_KeyRight:
		m_Cursor += m_Cursor < m_InputLength ? 1 : 0;

		break;
	case s_KeyHome:
		m_Cursor = 0;

		break;
	case s_KeyEnd:
		m_Cursor = m_InputLength;

		break;
	case s_KeyUp:
		BrowseHistory(-1);

		break;
	case s_KeyDown:
		BrowseHistory(1);

		break;
	case s_KeyPageUp:
		m_Scroll += s_ScrollRows;

		break;
	case s_KeyPageDown:
		m_Scroll -= s_ScrollRows;

		break;
	default:
		break;
	}
}

void CConsoleScreen::DrawLine(
	CUIRenderer& ui,
	CUIManager& manager,
	const ConsoleLine_t& line,
	float32 y) const
{
	const float32 ascent = ui.GetTextAscent();
	const WidgetRect_t expandedRect = manager.GetExpandedRect();
	const float32 left = expandedRect.m_X;
	const float32 top = expandedRect.m_Y + expandedRect.m_Height;

	ui.SetDrawColor(CColor::Black);
	ui.DrawText(
		line.m_Text,
		left + s_Margin + s_ShadowOffset,
		top - (y + s_ShadowOffset) - ascent);

	ui.SetDrawColor(s_TextColor);
	if (line.m_Level == ConsoleLevel_t::Warning)
	{
		ui.SetDrawColor(s_WarningColor);
	}
	else if (line.m_Level == ConsoleLevel_t::Error)
	{
		ui.SetDrawColor(s_ErrorColor);
	}

	ui.DrawText(
		line.m_Text,
		left + s_Margin,
		top - y - ascent);
}

void CConsoleScreen::RenderOverlay(CUIRenderer& ui, CUIManager& manager) const
{
	const int32 lineCount = CConsoleLog::GetLineCount();
	const int32 rows = lineCount < s_OverlayRows ? lineCount : s_OverlayRows;
	for (int32 i = 0; i < rows; i++)
	{
		ConsoleLine_t line;
		if (CConsoleLog::GetLine(rows - 1 - i, line))
		{
			DrawLine(ui, manager, line, s_OverlayTop + float32(i) * s_RowHeight);
		}
	}
}

void CConsoleScreen::RenderPanel(CUIRenderer& ui, CUIManager& manager)
{
	const WidgetRect_t expandedRect = manager.GetExpandedRect();
	const float32 left = expandedRect.m_X;
	const float32 top = expandedRect.m_Y + expandedRect.m_Height;
	const float32 expandedWidth = expandedRect.m_Width;
	const float32 expandedHeight = expandedRect.m_Height;

	const int32 pageRows =
		int32((expandedHeight * 0.5f - s_Margin) / s_RowHeight) - 1;

	const float32 inputY = s_Margin + float32(pageRows) * s_RowHeight;
	const int32 matchRows = m_MatchCount;
	const float32 panelHeight = inputY
		+ float32(matchRows + 1) * s_RowHeight
		+ s_Margin;

	ui.SetDrawColor(s_PanelColor);
	ui.DrawFilledRect(
		int32(CMaths::Floor(left)),
		int32(CMaths::Floor(top - panelHeight)),
		int32(CMaths::Ceil(left + expandedWidth)),
		int32(CMaths::Ceil(top)));

	const int32 maxScroll = CConsoleLog::GetLineCount() - pageRows;
	if (m_Scroll > maxScroll)
	{
		m_Scroll = maxScroll;
	}
	if (m_Scroll < 0)
	{
		m_Scroll = 0;
	}

	for (int32 i = 0; i < pageRows; i++)
	{
		ConsoleLine_t line;
		if (CConsoleLog::GetLine(m_Scroll + pageRows - 1 - i, line))
		{
			DrawLine(ui, manager, line, s_Margin + float32(i) * s_RowHeight);
		}
	}

	char text[s_MaxInputLength + 2];
	snprintf(text, sizeof(text), "] %s", m_Input);
	ui.SetDrawColor(CColor::White);
	ui.DrawText(
		text,
		left + s_Margin,
		top - inputY - ui.GetTextAscent());

	text[m_Cursor + 2] = '\0';
	const int32 cursorX = int32(left + s_Margin + ui.MeasureTextWidth(text));
	const int32 cursorY = int32(top - (inputY + s_FontSize));
	ui.DrawFilledRect(
		cursorX,
		cursorY,
		cursorX + 2,
		cursorY + int32(s_FontSize));

	for (int32 i = 0; i < matchRows; i++)
	{
		ui.SetDrawColor(i == m_MatchIndex ? CColor::White : s_MatchColor);
		ui.DrawText(
			m_pMatches[i],
			left + s_Margin * 2.0f,
			top -
				(inputY + float32(i + 1) * s_RowHeight) -
				ui.GetTextAscent());
	}
}
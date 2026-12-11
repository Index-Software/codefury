//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ConsoleLog.h"
#include "thread/ThreadMutex.h"

static const int32 s_MaxLines = 256;

static ConsoleLine_t s_Lines[s_MaxLines];
static ConsoleLine_t s_PendingLine;
static int32 s_PendingLength = 0;
static int32 s_LineCount = 0;
static int32 s_NextLine = 0;

static CThreadMutex& Mutex()
{
	static CThreadMutex s_Mutex;

	return s_Mutex;
}

static void CommitLine()
{
	if (s_PendingLength == 0)
	{
		return;
	}

	s_PendingLine.m_Text[s_PendingLength] = '\0';
	s_Lines[s_NextLine] = s_PendingLine;
	s_NextLine = (s_NextLine + 1) % s_MaxLines;
	if (s_LineCount < s_MaxLines)
	{
		s_LineCount++;
	}

	s_PendingLength = 0;
}

void CConsoleLog::Add(ConsoleLevel_t::Enum level, const char* pText)
{
	CThreadAutoLock lock(Mutex());

	for (; *pText; pText++)
	{
		if (*pText == '\n' || s_PendingLength == ConsoleLine_t::s_MaxLength - 1)
		{
			CommitLine();
		}

		if (*pText != '\n' && *pText != '\r')
		{
			s_PendingLine.m_Level = level;
			s_PendingLine.m_Text[s_PendingLength] = *pText == '\t'
				? ' '
				: *pText;
			s_PendingLength++;
		}
	}
}

void CConsoleLog::Clear()
{
	CThreadAutoLock lock(Mutex());

	s_LineCount = 0;
	s_PendingLength = 0;
}

int32 CConsoleLog::GetLineCount()
{
	CThreadAutoLock lock(Mutex());

	return s_LineCount;
}

bool CConsoleLog::GetLine(int32 age, ConsoleLine_t& outLine)
{
	CThreadAutoLock lock(Mutex());

	if (age < 0 || age >= s_LineCount)
	{
		return false;
	}

	outLine = s_Lines[(s_NextLine + s_MaxLines - 1 - age) % s_MaxLines];

	return true;
}
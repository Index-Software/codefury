//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CONSOLELOG_H
#define CONSOLELOG_H

#pragma once

#include "platform.h"

struct ConsoleLevel_t
{
	enum Enum
	{
		Message,
		Warning,
		Error
	};
};

struct ConsoleLine_t
{
	static const int32 s_MaxLength = 128;

	char m_Text[s_MaxLength];
	ConsoleLevel_t::Enum m_Level;
};

class CConsoleLog
{
public:
	static void Add(ConsoleLevel_t::Enum level, const char* pText);
	static void Clear();

	static int32 GetLineCount();
	static bool GetLine(int32 age, ConsoleLine_t& outLine);
};

#endif // CONSOLELOG_H
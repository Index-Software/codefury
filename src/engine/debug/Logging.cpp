//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Logging.h"
#include "dbg.h"
#include "config/ConsoleLog.h"
#include <stdio.h>

static void Log(
	LogLevel_t::Enum level,
	const char* pText)
{
	ConsoleLevel_t::Enum consoleLevel = ConsoleLevel_t::Message;

	switch (level)
	{
		case LogLevel_t::Warning:
			consoleLevel = ConsoleLevel_t::Warning;
			break;

		case LogLevel_t::Error:
			consoleLevel = ConsoleLevel_t::Error;
			break;

		case LogLevel_t::Message:
		default:
			break;
	}

	fputs(pText, stdout);
	CConsoleLog::Add(consoleLevel, pText);
}

void CLogging::Init()
{
	SetLogCallback(Log);
}
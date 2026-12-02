//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "dbg.h"
#include "config/ConsoleLog.h"
#include <stdarg.h>
#include <stdio.h>

static const int32 s_MaxMessageLength = 1024;

static void Print(
	ConsoleLevel_t::Enum level,
	const char* pPrefix,
	const char* pFormat,
	va_list args)
{
	char message[s_MaxMessageLength];
	const int32 prefixLength =
		snprintf(message, sizeof(message), "%s", pPrefix);
	vsnprintf(
		message + prefixLength,
		sizeof(message) - prefixLength,
		pFormat,
		args);

	fputs(message, stdout);
	CConsoleLog::Add(level, message);
}

void Msg(const char* pFormat, ...)
{
	va_list args;
	va_start(args, pFormat);
	Print(ConsoleLevel_t::Message, "", pFormat, args);
	va_end(args);
}

void Warning(const char* pFormat, ...)
{
	va_list args;
	va_start(args, pFormat);
	Print(ConsoleLevel_t::Warning, "[WARNING] ", pFormat, args);
	va_end(args);
}

void Error(const char* pFormat, ...)
{
	va_list args;
	va_start(args, pFormat);
	Print(ConsoleLevel_t::Error, "[ERROR] ", pFormat, args);
	va_end(args);
}
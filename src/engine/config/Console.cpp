//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Console.h"
#include "ConCommand.h"
#include "ConfigVar.h"
#include "ConsoleLog.h"
#include "application/Application.h"
#include "dbg.h"
#include <stdlib.h>
#include <string.h>

static void PrintConfigVar(const CConfigVar& configVar)
{
	char value[CConfigVar::s_MaxValueLength];
	configVar.FormatValue(value);

	Msg("\"%s\" = \"%s\"\n", configVar.GetName(), value);

	if (configVar.GetHelp()[0])
	{
		Msg("  %s\n", configVar.GetHelp());
	}
}

static void SetConfigVar(CConfigVar& configVar, const char* pValue)
{
	if (configVar.IsReadOnly())
	{
		Warning("[CConsole] %s is read only\n", configVar.GetName());

		return;
	}

	configVar.SetFromString(pValue);

	if (configVar.GetFlags() & ConfigVarNeedsApply)
	{
		Msg("%s applies after a restart\n", configVar.GetName());
	}
}

static float32 ParseValue(const char* pValue)
{
	if (strcmp(pValue, "true") == 0)
	{
		return 1.0f;
	}

	return float32(atof(pValue));
}

static void QuitCommand(const CCommand&)
{
	CApplication::Quit();
}

static void HelpCommand(const CCommand& args)
{
	if (args.ArgC() < 2)
	{
		Msg("Usage: help <name>, cvarlist shows every name\n");

		return;
	}

	const CConfigVar* pConfigVar = CConfigVarManager::Find(args.Arg(1));
	if (pConfigVar)
	{
		PrintConfigVar(*pConfigVar);

		return;
	}

	const CConCommand* pCommand = CConCommand::Find(args.Arg(1));
	if (pCommand)
	{
		Msg("%s\n  %s\n", pCommand->GetName(), pCommand->GetHelp());

		return;
	}

	Warning("[CConsole] Unknown name %s\n", args.Arg(1));
}

static void CvarListCommand(const CCommand& args)
{
	const char* pPrefix = args.Arg(1);
	const size_t prefixLength = strlen(pPrefix);
	int32 count = 0;

	for (const CConCommand* pCommand = CConCommand::GetFirst(); pCommand;
		pCommand = pCommand->GetNext())
	{
		if (strncmp(pCommand->GetName(), pPrefix, prefixLength) == 0)
		{
			Msg("%s : %s\n", pCommand->GetName(), pCommand->GetHelp());
			count++;
		}
	}

	for (const CConfigVar* pVar = CConfigVar::GetFirst(); pVar;
		pVar = pVar->GetNext())
	{
		if (strncmp(pVar->GetName(), pPrefix, prefixLength) == 0)
		{
			char value[CConfigVar::s_MaxValueLength];
			pVar->FormatValue(value);
			const char* pSeparator = pVar->GetHelp()[0] ? " : " : "";
			Msg(
				"%s = %s%s%s\n",
				pVar->GetName(),
				value,
				pSeparator,
				pVar->GetHelp());
			count++;
		}
	}

	Msg("%d listed\n", count);
}

static void ToggleCommand(const CCommand& args)
{
	CConfigVar* pConfigVar = CConfigVarManager::Find(args.Arg(1));
	if (!pConfigVar)
	{
		Warning("[CConsole] Usage: toggle <cvar> [value ...]\n");

		return;
	}

	const char* pValue = pConfigVar->GetBool() ? "0" : "1";
	if (args.ArgC() > 2)
	{
		// The value after the current one, or the first
		pValue = args.Arg(2);
		for (int32 i = 2; i < args.ArgC() - 1; i++)
		{
			if (ParseValue(args.Arg(i)) == pConfigVar->GetFloat())
			{
				pValue = args.Arg(i + 1);

				break;
			}
		}
	}

	SetConfigVar(*pConfigVar, pValue);
	PrintConfigVar(*pConfigVar);
}

static void ClearCommand(const CCommand&)
{
	CConsoleLog::Clear();
}

static CConCommand s_quit("quit", QuitCommand, "Close the game");
static CConCommand s_help("help", HelpCommand, "Describe a command or convar");
static CConCommand s_cvarList(
	"cvarlist",
	CvarListCommand,
	"List commands and convars, optionally by prefix");
static CConCommand s_toggle(
	"toggle",
	ToggleCommand,
	"Flip a convar, or cycle it through the given values");
static CConCommand s_clear("clear", ClearCommand, "Clear the console");

void CConsole::Execute(const char* pLine)
{
	const CCommand args(pLine);
	if (args.ArgC() == 0)
	{
		return;
	}

	const CConCommand* pCommand = CConCommand::Find(args.Arg(0));
	if (pCommand)
	{
		pCommand->Dispatch(args);

		return;
	}

	CConfigVar* pConfigVar = CConfigVarManager::Find(args.Arg(0));
	if (!pConfigVar)
	{
		Warning("[CConsole] Unknown command %s\n", args.Arg(0));

		return;
	}

	if (args.ArgC() > 1)
	{
		SetConfigVar(*pConfigVar, args.Arg(1));
	}
	else
	{
		PrintConfigVar(*pConfigVar);
	}
}
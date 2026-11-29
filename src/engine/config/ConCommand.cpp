//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ConCommand.h"
#include <string.h>

static CConCommand* s_pFirstCommand = CF_NULL;

static bool IsSpace(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

CCommand::CCommand(const char* pLine) :
	m_ArgC(0)
{
	memset(m_Args, 0, sizeof(m_Args));

	while (pLine && *pLine && m_ArgC < s_MaxArgs)
	{
		while (IsSpace(*pLine))
		{
			pLine++;
		}

		if (!*pLine)
		{
			break;
		}

		int32 length = 0;
		while (*pLine && !IsSpace(*pLine))
		{
			if (length < s_MaxArgLength - 1)
			{
				m_Args[m_ArgC][length++] = *pLine;
			}

			pLine++;
		}

		m_ArgC++;
	}
}

int32 CCommand::ArgC() const
{
	return m_ArgC;
}

const char* CCommand::Arg(int32 index) const
{
	if (index < 0 || index >= m_ArgC)
	{
		return "";
	}

	return m_Args[index];
}

CConCommand::CConCommand(
	const char* pName,
	ConCommandCallback_t pCallback,
	const char* pHelp) :
	m_pName(pName),
	m_pHelp(pHelp),
	m_pCallback(pCallback),
	m_pNext(s_pFirstCommand)
{
	s_pFirstCommand = this;
}

const char* CConCommand::GetName() const
{
	return m_pName;
}

const char* CConCommand::GetHelp() const
{
	return m_pHelp;
}

void CConCommand::Dispatch(const CCommand& args) const
{
	m_pCallback(args);
}

CConCommand* CConCommand::GetNext() const
{
	return m_pNext;
}

CConCommand* CConCommand::GetFirst()
{
	return s_pFirstCommand;
}

CConCommand* CConCommand::Find(const char* pName)
{
	for (CConCommand* pCommand = s_pFirstCommand; pCommand;
		pCommand = pCommand->m_pNext)
	{
		if (strcmp(pCommand->m_pName, pName) == 0)
		{
			return pCommand;
		}
	}

	return CF_NULL;
}
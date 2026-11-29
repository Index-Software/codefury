//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CONCOMMAND_H
#define CONCOMMAND_H

#pragma once

#include "platform.h"

class CCommand
{
public:
	explicit CCommand(const char* pLine);

	int32 ArgC() const;
	const char* Arg(int32 index) const;
private:
	static const int32 s_MaxArgs = 8;
	static const int32 s_MaxArgLength = 64;

	char m_Args[s_MaxArgs][s_MaxArgLength];
	int32 m_ArgC;
};

typedef void (*ConCommandCallback_t)(const CCommand& args);

class CConCommand
{
public:
	CConCommand(
		const char* pName,
		ConCommandCallback_t pCallback,
		const char* pHelp);

	const char* GetName() const;
	const char* GetHelp() const;
	void Dispatch(const CCommand& args) const;

	CConCommand* GetNext() const;
	static CConCommand* GetFirst();
	static CConCommand* Find(const char* pName);
private:
	const char* m_pName;
	const char* m_pHelp;
	ConCommandCallback_t m_pCallback;
	CConCommand* m_pNext;
};

#endif // CONCOMMAND_H
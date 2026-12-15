//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ConfigVar.h"
#include "dbg.h"
#include "utils/UtlMemory.h"
#include "utils/UtlVector.h"
#include "utils/Utils.h"
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* const g_ConfigFilePath = "cfg/config.cfg";

static CConfigVar* s_pFirstVar = CF_NULL;
static CConfigVar* s_pLastVar = CF_NULL;

struct PendingConfigVar_t
{
	CFixedString m_Name;
	CFixedString m_Value;
};

static CUtlVector<PendingConfigVar_t> s_PendingVars;

CConfigVar::CConfigVar(
	const char* pName,
	float32 defaultValue,
	uint32 flags,
	const char* pHelp) :
	m_Help(pHelp ? pHelp : ""),
	m_pNext(CF_NULL),
	m_FloatValue(defaultValue),
	m_Min(0.0f),
	m_Max(0.0f),
	m_Flags(flags),
	m_Type(ConfigVarType_t::Float),
	m_HasMin(false),
	m_HasMax(false)
{
	memset(m_Name, 0, sizeof(m_Name));
	strncpy(m_Name, pName, sizeof(m_Name) - 1);

	Register();
}

CConfigVar::CConfigVar(
	const char* pName,
	float32 defaultValue,
	uint32 flags,
	float32 minValue,
	float32 maxValue,
	const char* pHelp) :
	m_Help(pHelp ? pHelp : ""),
	m_pNext(CF_NULL),
	m_FloatValue(defaultValue),
	m_Min(minValue),
	m_Max(maxValue),
	m_Flags(flags),
	m_Type(ConfigVarType_t::Float),
	m_HasMin(true),
	m_HasMax(true)
{
	memset(m_Name, 0, sizeof(m_Name));
	strncpy(m_Name, pName, sizeof(m_Name) - 1);

	Register();
}

CConfigVar::CConfigVar(
	const char* pName,
	int32 defaultValue,
	uint32 flags,
	const char* pHelp) :
	m_Help(pHelp ? pHelp : ""),
	m_pNext(CF_NULL),
	m_IntValue(defaultValue),
	m_Min(0.0f),
	m_Max(0.0f),
	m_Flags(flags),
	m_Type(ConfigVarType_t::Int),
	m_HasMin(false),
	m_HasMax(false)
{
	memset(m_Name, 0, sizeof(m_Name));
	strncpy(m_Name, pName, sizeof(m_Name) - 1);

	Register();
}

CConfigVar::CConfigVar(
	const char* pName,
	int32 defaultValue,
	uint32 flags,
	int32 minValue,
	int32 maxValue,
	const char* pHelp) :
	m_Help(pHelp ? pHelp : ""),
	m_pNext(CF_NULL),
	m_IntValue(defaultValue),
	m_Min(float32(minValue)),
	m_Max(float32(maxValue)),
	m_Flags(flags),
	m_Type(ConfigVarType_t::Int),
	m_HasMin(true),
	m_HasMax(true)
{
	memset(m_Name, 0, sizeof(m_Name));
	strncpy(m_Name, pName, sizeof(m_Name) - 1);

	Register();
}

CConfigVar::CConfigVar(
	const char* pName,
	bool defaultValue,
	uint32 flags,
	const char* pHelp) :
	m_Help(pHelp ? pHelp : ""),
	m_pNext(CF_NULL),
	m_BoolValue(defaultValue),
	m_Min(0.0f),
	m_Max(0.0f),
	m_Flags(flags),
	m_Type(ConfigVarType_t::Bool),
	m_HasMin(false),
	m_HasMax(false)
{
	memset(m_Name, 0, sizeof(m_Name));
	strncpy(m_Name, pName, sizeof(m_Name) - 1);

	Register();
}

float32 CConfigVar::GetFloat() const
{
	if (m_Type == ConfigVarType_t::Float)
	{
		return m_FloatValue;
	}

	if (m_Type == ConfigVarType_t::Int)
	{
		return float32(m_IntValue);
	}

	return m_BoolValue ? 1.0f : 0.0f;
}

int32 CConfigVar::GetInt() const
{
	if (m_Type == ConfigVarType_t::Float)
	{
		return int32(m_FloatValue);
	}

	if (m_Type == ConfigVarType_t::Bool)
	{
		return m_BoolValue ? 1 : 0;
	}

	return m_IntValue;
}

bool CConfigVar::GetBool() const
{
	if (m_Type == ConfigVarType_t::Bool)
	{
		return m_BoolValue;
	}

	return GetFloat() != 0.0f;
}

const char* CConfigVar::GetName() const
{
	return m_Name;
}

const char* CConfigVar::GetHelp() const
{
	return m_Help.c_str();
}

void CConfigVar::FormatValue(char (&buffer)[s_MaxValueLength]) const
{
	if (m_Type == ConfigVarType_t::Float)
	{
		sprintf(buffer, "%g", m_FloatValue);
	}
	else if (m_Type == ConfigVarType_t::Int)
	{
		sprintf(buffer, "%d", m_IntValue);
	}
	else
	{
		strcpy(buffer, m_BoolValue ? "true" : "false");
	}
}

uint32 CConfigVar::GetFlags() const
{
	return m_Flags;
}

ConfigVarType_t::Enum CConfigVar::GetType() const
{
	return m_Type;
}

bool CConfigVar::IsReadOnly() const
{
	return (m_Flags & ConfigVarReadOnly) != 0;
}

void CConfigVar::SetFloat(float32 value)
{
	if (m_Type != ConfigVarType_t::Float || IsReadOnly())
	{
		return;
	}

	m_FloatValue = value;

	Clamp();
}

void CConfigVar::SetInt(int32 value)
{
	if (m_Type != ConfigVarType_t::Int || IsReadOnly())
	{
		return;
	}

	m_IntValue = value;

	Clamp();
}

void CConfigVar::SetBool(bool value)
{
	if (m_Type != ConfigVarType_t::Bool || IsReadOnly())
	{
		return;
	}

	m_BoolValue = value;
}

void CConfigVar::SetFromString(const char* pValue)
{
	if (m_Type == ConfigVarType_t::Float)
	{
		SetFloat(float32(atof(pValue)));
	}
	else if (m_Type == ConfigVarType_t::Int)
	{
		SetInt(int32(atoi(pValue)));
	}
	else
	{
		SetBool(strcmp(pValue, "true") == 0 || strcmp(pValue, "1") == 0);
	}
}

CConfigVar* CConfigVar::GetNext() const
{
	return m_pNext;
}

CConfigVar* CConfigVar::GetFirst()
{
	return s_pFirstVar;
}

float32 CConfigVar::FindFloat(const char* pName)
{
	CConfigVar* pConfigVar = CConfigVarManager::Find(pName);
	if (!pConfigVar)
	{
		Warning("[CConfigVar] CVar %s not found\n", pName);

		return 0.0f;
	}

	return pConfigVar->GetFloat();
}

int32 CConfigVar::FindInt(const char* pName)
{
	CConfigVar* pConfigVar = CConfigVarManager::Find(pName);
	if (!pConfigVar)
	{
		Warning("[CConfigVar] CVar %s not found\n", pName);

		return 0;
	}

	return pConfigVar->GetInt();
}

bool CConfigVar::FindBool(const char* pName)
{
	CConfigVar* pConfigVar = CConfigVarManager::Find(pName);
	if (!pConfigVar)
	{
		Warning("[CConfigVar] CVar %s not found\n", pName);

		return false;
	}

	return pConfigVar->GetBool();
}

void CConfigVar::AssignFloat(const char* pName, float32 value)
{
	CConfigVar* pConfigVar = CConfigVarManager::Find(pName);
	if (!pConfigVar)
	{
		Warning("[CConfigVar] CVar %s not found\n", pName);

		return;
	}

	pConfigVar->SetFloat(value);
}

void CConfigVar::AssignInt(const char* pName, int32 value)
{
	CConfigVar* pConfigVar = CConfigVarManager::Find(pName);
	if (!pConfigVar)
	{
		Warning("[CConfigVar] CVar %s not found\n", pName);

		return;
	}

	pConfigVar->SetInt(value);
}

void CConfigVar::AssignBool(const char* pName, bool value)
{
	CConfigVar* pConfigVar = CConfigVarManager::Find(pName);
	if (!pConfigVar)
	{
		Warning("[CConfigVar] CVar %s not found\n", pName);

		return;
	}

	pConfigVar->SetBool(value);
}

bool CConfigVar::RegisterFloat(
	const char* pName,
	float32 defaultValue,
	float32 minValue,
	float32 maxValue,
	const char* pHelp,
	bool archived)
{
	void* pMemory = CUtlMemory::Alloc(sizeof(CConfigVar));
	if (!pMemory)
	{
		Warning("[CConfigVar] Failed to allocate config var %s\n", pName);

		return false;
	}

	new(pMemory) CConfigVar(
		pName,
		defaultValue,
		archived ? ConfigVarArchive : ConfigVarNone,
		minValue,
		maxValue,
		pHelp);
	return true;
}

bool CConfigVar::RegisterInt(
	const char* pName,
	int32 defaultValue,
	int32 minValue,
	int32 maxValue,
	const char* pHelp,
	bool archived)
{
	void* pMemory = CUtlMemory::Alloc(sizeof(CConfigVar));
	if (!pMemory)
	{
		Warning("[CConfigVar] Failed to allocate config var %s\n", pName);

		return false;
	}

	new(pMemory) CConfigVar(
		pName,
		defaultValue,
		archived ? ConfigVarArchive : ConfigVarNone,
		minValue,
		maxValue,
		pHelp);
	return true;
}

bool CConfigVar::RegisterBool(
	const char* pName,
	bool defaultValue,
	const char* pHelp,
	bool archived)
{
	void* pMemory = CUtlMemory::Alloc(sizeof(CConfigVar));
	if (!pMemory)
	{
		Warning("[CConfigVar] Failed to allocate config var %s\n", pName);

		return false;
	}

	new(pMemory) CConfigVar(
		pName,
		defaultValue,
		archived ? ConfigVarArchive : ConfigVarNone,
		pHelp);
	return true;
}

void CConfigVar::Register()
{
	m_pNext = CF_NULL;

	if (s_pLastVar)
	{
		s_pLastVar->m_pNext = this;
	}
	else
	{
		s_pFirstVar = this;
	}

	s_pLastVar = this;

	for (int32 i = 0; i < s_PendingVars.Count(); i++)
	{
		if (s_PendingVars[i].m_Name == CFixedString(m_Name))
		{
			SetFromString(s_PendingVars[i].m_Value.c_str());
			s_PendingVars.RemoveAt(i);

			break;
		}
	}
}

void CConfigVar::Clamp()
{
	if (m_Type == ConfigVarType_t::Float)
	{
		if (m_HasMin && m_FloatValue < m_Min)
		{
			m_FloatValue = m_Min;
		}

		if (m_HasMax && m_FloatValue > m_Max)
		{
			m_FloatValue = m_Max;
		}
	}
	else if (m_Type == ConfigVarType_t::Int)
	{
		if (m_HasMin && m_IntValue < int32(m_Min))
		{
			m_IntValue = int32(m_Min);
		}

		if (m_HasMax && m_IntValue > int32(m_Max))
		{
			m_IntValue = int32(m_Max);
		}
	}
}

CConfigVar* CConfigVarManager::Find(const char* pName)
{
	for (CConfigVar* pVar = CConfigVar::GetFirst(); pVar;
		pVar = pVar->GetNext())
	{
		if (strcmp(pVar->GetName(), pName) == 0)
		{
			return pVar;
		}
	}

	return CF_NULL;
}

bool CConfigVarManager::Load(const char* pFilename)
{
	CFixedString contents = CUtils::ReadFile(CFixedString(pFilename));
	if (contents.IsEmpty())
	{
		return false;
	}

	const char* pData = contents.c_str();
	char line[256];
	int32 unknownCount = 0;

	while (pData && *pData)
	{
		const char* pLineEnd = strchr(pData, '\n');
		uint32 lineLength = pLineEnd
			? uint32(pLineEnd - pData)
			: uint32(strlen(pData));
		if (lineLength >= sizeof(line))
		{
			lineLength = uint32(sizeof(line) - 1);
		}
		memcpy(line, pData, lineLength);
		line[lineLength] = '\0';
		pData = pLineEnd ? pLineEnd + 1 : pData + strlen(pData);

		char name[64];
		char value[64];

		if (line[0] == '#' || line[0] == '/' ||
			sscanf(line, "%63s %63s", name, value) != 2)
		{
			continue;
		}

		CConfigVar* pVar = Find(name);
		if (pVar)
		{
			pVar->SetFromString(value);
		}
		else
		{
			unknownCount++;
			bool bStashed = false;
			for (int32 i = 0; i < s_PendingVars.Count(); i++)
			{
				if (s_PendingVars[i].m_Name == CFixedString(name))
				{
					s_PendingVars[i].m_Value = value;
					bStashed = true;

					break;
				}
			}

			if (!bStashed)
			{
				PendingConfigVar_t pending;
				pending.m_Name = name;
				pending.m_Value = value;
				s_PendingVars.AddToTail(pending);
			}
		}
	}

	if (unknownCount > 0)
	{
		Warning(
			"[CConfigVarManager] Skipped %d unknown config entries\n",
			unknownCount);
	}

	return true;
}

bool CConfigVarManager::Save(const char* pFilename)
{
	CFixedString contents;
	char line[128];

	for (CConfigVar* pVar = CConfigVar::GetFirst(); pVar;
		pVar = pVar->GetNext())
	{
		if (!(pVar->GetFlags() & ConfigVarArchive))
		{
			continue;
		}

		char value[CConfigVar::s_MaxValueLength];
		pVar->FormatValue(value);
		sprintf(line, "%s %s\n", pVar->GetName(), value);

		contents = contents + line;
	}

	return CUtils::WriteFile(CFixedString(pFilename), contents);
}
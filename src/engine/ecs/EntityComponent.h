//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ENTITY_COMPONENT_H
#define ENTITY_COMPONENT_H

#pragma once

#include "platform.h"
#include "utils/RefCounted.h"
#include <string.h>

class CEntityRegistry;

class CEntityComponent : public CRefCounted
{
public:
	CEntityComponent() :
		m_TypeId(0)
	{
	}

	virtual ~CEntityComponent() CF_OVERRIDE
	{
	}

	virtual const char* TypeName() const
	{
		return "EntityComponent";
	}

	virtual bool IsType(const char* pTypeName) const
	{
		return strcmp(TypeName(), pTypeName) == 0;
	}

	bool IsType(int32 typeId) const
	{
		return typeId != 0 && m_TypeId == typeId;
	}

	int32 GetTypeId() const
	{
		return m_TypeId;
	}

	virtual bool OnSceneLoaded()
	{
		return true;
	}

private:
	friend class CEntityRegistry;

	int32 m_TypeId;
};

#endif // ENTITY_COMPONENT_H
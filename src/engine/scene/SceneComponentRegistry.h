//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENE_COMPONENT_REGISTRY_H
#define SCENE_COMPONENT_REGISTRY_H

#pragma once

#include "platform.h"
#include "ecs/EntityComponent.h"
#include "scene/SceneValue.h"
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"
#include "utils/AssetDatabase.h"
#include "utils/Color.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"
#include <float.h>
#include <limits.h>
#include <string.h>

struct SceneComponentData_t;

template<int MinValue = INT_MIN, int MaxValue = INT_MAX>
struct ScenePropertyRange_t
{
	enum
	{
		Min = MinValue,
		Max = MaxValue
	};
};

template<typename T>
struct ScenePropertyTraits_t;

static inline bool SceneIsFinite(float32 value)
{
	return value == value && value <= FLT_MAX && value >= -FLT_MAX;
}

static inline bool SceneIsFinite(float64 value)
{
	return value == value && value <= DBL_MAX && value >= -DBL_MAX;
}

static inline bool SceneFloatInRange(float64 value)
{
	return SceneIsFinite(value) &&
		value <= float64(FLT_MAX) &&
		value >= -float64(FLT_MAX);
}

static inline bool SceneElementToFloat(
	const SceneValueElement_t& element,
	float32& outValue)
{
	if (element.m_Type == SceneValueType_t::Int)
	{
		outValue = float32(element.m_Int);

		return true;
	}

	if (element.m_Type == SceneValueType_t::Float &&
		SceneFloatInRange(element.m_Float))
	{
		outValue = float32(element.m_Float);

		return true;
	}

	return false;
}

static inline bool SceneElementToDouble(
	const SceneValueElement_t& element,
	float64& outValue)
{
	if (element.m_Type == SceneValueType_t::Int)
	{
		outValue = float64(element.m_Int);

		return true;
	}

	if (element.m_Type == SceneValueType_t::Float &&
		SceneIsFinite(element.m_Float))
	{
		outValue = element.m_Float;

		return true;
	}

	return false;
}

static inline bool SceneGUIDFromString(
	const CFixedString& text,
	AssetGUID_t& outGUID)
{
	if (text.Length() != 32)
	{
		return false;
	}

	AssetGUID_t parsed;
	if (!parsed.ReadHex(text.c_str()) || !parsed.IsValid())
	{
		return false;
	}

	outGUID = parsed;

	return true;
}

template<>
struct ScenePropertyTraits_t<bool> :
	ScenePropertyRange_t<>
{
	static bool From(const SceneValue_t& value, bool& outValue)
	{
		if (value.m_Type != SceneValueType_t::Bool)
		{
			return false;
		}

		outValue = value.m_Bool;

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<int32> :
	ScenePropertyRange_t<>
{
	static bool From(const SceneValue_t& value, int32& outValue)
	{
		if (value.m_Type != SceneValueType_t::Int ||
			value.m_Int < Min ||
			value.m_Int > Max)
		{
			return false;
		}

		outValue = value.m_Int;

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<float32> :
	ScenePropertyRange_t<>
{
	static bool From(const SceneValue_t& value, float32& outValue)
	{
		if (value.m_Type == SceneValueType_t::Int)
		{
			outValue = float32(value.m_Int);

			return true;
		}

		if (value.m_Type == SceneValueType_t::Float &&
			SceneFloatInRange(value.m_Float))
		{
			outValue = float32(value.m_Float);

			return true;
		}

		return false;
	}
};

template<>
struct ScenePropertyTraits_t<float64> :
	ScenePropertyRange_t<>
{
	static bool From(const SceneValue_t& value, float64& outValue)
	{
		if (value.m_Type == SceneValueType_t::Int)
		{
			outValue = float64(value.m_Int);

			return true;
		}

		if (value.m_Type == SceneValueType_t::Float &&
			SceneIsFinite(value.m_Float))
		{
			outValue = value.m_Float;

			return true;
		}

		return false;
	}
};

template<>
struct ScenePropertyTraits_t<CVector3> :
	ScenePropertyRange_t<>
{
	static bool From(
		const SceneValue_t& value,
		CVector3& outValue)
	{
		if (value.m_Type != SceneValueType_t::Array ||
			value.m_Elements.Count() != 3)
		{
			return false;
		}

		CVector3 parsed;
		float32* components[3] = { &parsed.m_X, &parsed.m_Y, &parsed.m_Z };
		for (int32 i = 0; i < 3; i++)
		{
			if (!SceneElementToFloat(value.m_Elements[i], *components[i]))
			{
				return false;
			}
		}

		outValue = parsed;

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<CVector3d> :
	ScenePropertyRange_t<>
{
	static bool From(
		const SceneValue_t& value,
		CVector3d& outValue)
	{
		if (value.m_Type != SceneValueType_t::Array ||
			value.m_Elements.Count() != 3)
		{
			return false;
		}

		CVector3d parsed;
		float64* components[3] = { &parsed.m_X, &parsed.m_Y, &parsed.m_Z };
		for (int32 i = 0; i < 3; i++)
		{
			if (!SceneElementToDouble(value.m_Elements[i], *components[i]))
			{
				return false;
			}
		}

		outValue = parsed;

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<CColor> :
	ScenePropertyRange_t<>
{
	static bool From(const SceneValue_t& value, CColor& outValue)
	{
		if (value.m_Type != SceneValueType_t::Array ||
			value.m_Elements.Count() != 4)
		{
			return false;
		}

		CColor parsed;
		float32* components[4] =
		{
			&parsed.m_R,
			&parsed.m_G,
			&parsed.m_B,
			&parsed.m_A
		};
		for (int32 i = 0; i < 4; i++)
		{
			if (!SceneElementToFloat(value.m_Elements[i], *components[i]))
			{
				return false;
			}
		}

		outValue = parsed;

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<AssetGUID_t> :
	ScenePropertyRange_t<>
{
	static bool From(
		const SceneValue_t& value,
		AssetGUID_t& outValue)
	{
		if (value.m_Type == SceneValueType_t::Null)
		{
			outValue = AssetGUID_t();

			return true;
		}

		if (value.m_Type != SceneValueType_t::String)
		{
			return false;
		}

		return SceneGUIDFromString(value.m_String, outValue);
	}
};

template<>
struct ScenePropertyTraits_t<CFixedString> :
	ScenePropertyRange_t<>
{
	static bool From(
		const SceneValue_t& value,
		CFixedString& outValue)
	{
		if (value.m_Type != SceneValueType_t::String)
		{
			return false;
		}

		outValue = value.m_String;

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<CUtlVector<AssetGUID_t> > :
	ScenePropertyRange_t<>
{
	static bool From(
		const SceneValue_t& value,
		CUtlVector<AssetGUID_t>& outValue)
	{
		if (value.m_Type == SceneValueType_t::Null)
		{
			outValue = CUtlVector<AssetGUID_t>();

			return true;
		}

		if (value.m_Type != SceneValueType_t::Array ||
			value.m_Elements.Count() > 64)
		{
			return false;
		}

		CUtlVector<AssetGUID_t> parsed;
		for (int32 i = 0; i < value.m_Elements.Count(); i++)
		{
			const SceneValueElement_t& element = value.m_Elements[i];
			AssetGUID_t guid;
			if (element.m_Type == SceneValueType_t::Null)
			{
				guid = AssetGUID_t();
			}
			else if (element.m_Type != SceneValueType_t::String ||
				!SceneGUIDFromString(element.m_String, guid))
			{
				return false;
			}

			parsed.AddToTail(guid);
		}

		outValue = parsed;

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<CUtlVector<float32> > :
	ScenePropertyRange_t<>
{
	static bool From(
		const SceneValue_t& value,
		CUtlVector<float32>& outValue)
	{
		if (value.m_Type == SceneValueType_t::Null)
		{
			outValue = CUtlVector<float32>();

			return true;
		}

		if (value.m_Type != SceneValueType_t::Array)
		{
			return false;
		}

		CUtlVector<float32> parsed;
		for (int32 i = 0; i < value.m_Elements.Count(); i++)
		{
			float32 component;
			if (!SceneElementToFloat(value.m_Elements[i], component))
			{
				return false;
			}

			parsed.AddToTail(component);
		}

		outValue = parsed;

		return true;
	}
};

template<typename C, typename F>
bool SceneAssignMember(
	CEntityComponent* pComponent,
	const uint8* pMemberData,
	const SceneValue_t& value)
{
	F C::*pMember;
	memcpy(&pMember, pMemberData, sizeof(pMember));
	F converted;
	if (!ScenePropertyTraits_t<F>::From(value, converted))
	{
		return false;
	}

	static_cast<C*>(pComponent)->*pMember = converted;

	return true;
}

struct SceneComponentProperty_t
{
	typedef bool (*AssignFn)(
		CEntityComponent* pComponent,
		const uint8* pMemberData,
		const SceneValue_t& value);

	uint8 m_MemberData[16];
	const char* m_Name;
	AssignFn m_AssignMember;

	SceneComponentProperty_t() :
		m_Name(CF_NULL),
		m_AssignMember(CF_NULL)
	{
		memset(m_MemberData, 0, sizeof(m_MemberData));
	}

	template<typename C, typename F>
	SceneComponentProperty_t(const char* pName, F C::*pMember) :
		m_Name(pName),
		m_AssignMember(&SceneAssignMember<C, F>)
	{
		typedef char MemberPointerSizeCheck[
			sizeof(pMember) <= sizeof(m_MemberData) ? 1 : -1];
		memset(m_MemberData, 0, sizeof(m_MemberData));
		memcpy(m_MemberData, &pMember, sizeof(pMember));
		static_cast<void>(sizeof(MemberPointerSizeCheck));
	}
};

typedef CRef<CEntityComponent> (*SceneComponentFactory_t)();

template<typename T>
CRef<CEntityComponent> CreateSceneComponent()
{
	CRef<T> component = CRef<T>::Create();
	if (!component.IsValid())
	{
		return CRef<CEntityComponent>();
	}

	return CRef<CEntityComponent>(component.Get());
}

struct SceneComponentType_t
{
	CFixedString m_TypeName;
	int32 m_TypeId;
	CUtlVector<SceneComponentProperty_t> m_Properties;
	SceneComponentFactory_t m_Factory;

	SceneComponentType_t() :
		m_TypeId(0),
		m_Factory(CF_NULL)
	{
	}

	int32 GetTypeId() const
	{
		return m_TypeId;
	}
};

class CSceneComponentRegistry
{
public:
	static void Register(
		const char* pTypeName,
		SceneComponentFactory_t pFactory,
		const SceneComponentProperty_t* pProperties,
		int32 count);

	template<typename T, int N>
	static void Register(
		const char* pTypeName,
		const SceneComponentProperty_t (&properties)[N])
	{
		Register(
			pTypeName,
			&CreateSceneComponent<T>,
			properties,
			N);
	}

	static const SceneComponentType_t* FindType(const char* pTypeName);
	static const SceneComponentType_t* FindTypeById(int32 typeId);
	static int32 FindTypeIdByTypeName(const char* pTypeName);
	static const SceneComponentProperty_t* FindProperty(
		const SceneComponentType_t& type,
		const char* pName);
	static bool ApplyProperty(
		CEntityComponent* pComponent,
		const SceneComponentProperty_t& property,
		const SceneValue_t& value);
	static bool ApplyProperties(
		CEntityComponent* pComponent,
		const SceneComponentType_t& type,
		const SceneComponentData_t& componentData,
		const char* pEntityName);
private:
	static CUtlVector<SceneComponentType_t>& Instance();
	static SceneComponentType_t* FindTypeMutable(const char* pTypeName);
};

template<typename T>
class CSceneComponentRegistrar
{
public:
	CSceneComponentRegistrar()
	{
		T::RegisterSchema();
	}
};

#define SCENE_REGISTER_COMPONENT(Class) \
	static const CSceneComponentRegistrar<Class> s_##Class##Registration

#endif // SCENE_COMPONENT_REGISTRY_H
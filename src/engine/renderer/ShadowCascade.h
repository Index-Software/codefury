//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SHADOWCASCADE_H
#define SHADOWCASCADE_H

#pragma once

#include "platform.h"
#include "Vector4.h"

struct ShadowCascadeSplits_t
{
	enum
	{
		MaxCount = 3,
		MaxCascadeCount = MaxCount + 1
	};

	float32 m_Splits[MaxCount];
	int32 m_Count;

	ShadowCascadeSplits_t() :
		m_Count(0)
	{
		for (int32 i = 0; i < MaxCount; i++)
		{
			m_Splits[i] = 0.0f;
		}
	}

	int32 Count() const
	{
		return m_Count;
	}

	bool IsEmpty() const
	{
		return m_Count == 0;
	}

	float32 operator[](int32 index) const
	{
		return m_Splits[index];
	}

	void RemoveAll()
	{
		m_Count = 0;
	}

	bool Set(const float32* pSplits, int32 count)
	{
		if (count < 0 || count > MaxCount ||
			(count > 0 && pSplits == CF_NULL))
		{
			return false;
		}

		float32 previous = 0.0f;
		for (int32 i = 0; i < count; i++)
		{
			const float32 value = pSplits[i];
			if (!(value > previous) || !(value < 1.0f))
			{
				return false;
			}

			previous = value;
		}

		for (int32 i = 0; i < count; i++)
		{
			m_Splits[i] = pSplits[i];
		}

		for (int32 i = count; i < MaxCount; i++)
		{
			m_Splits[i] = 0.0f;
		}
		m_Count = count;

		return true;
	}
};

struct ShadowCascade_t
{
	CVector4 m_Scale[4];
	CVector4 m_Offset[4];
	CVector4 m_Params;

	ShadowCascade_t() :
		m_Params(1.0f, 1.0f, 0.0f, 0.0f)
	{
		for (int32 i = 0; i < 4; i++)
		{
			m_Scale[i] = CVector4(1.0f, 1.0f, 1.0f, 1.0f);
			m_Offset[i] = CVector4(0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
};

#endif // SHADOWCASCADE_H
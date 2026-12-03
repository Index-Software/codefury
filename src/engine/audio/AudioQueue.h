//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef AUDIO_QUEUE_H
#define AUDIO_QUEUE_H

#pragma once

#include "platform.h"

template<typename T, uint32 Size>
class CAudioQueue
{
public:
	CAudioQueue() :
		m_Read(0),
		m_Write(0)
	{
	}

	bool Push(const T& item)
	{
		const uint32 write = m_Write;
		if (write - m_Read == Size)
		{
			return false;
		}

		m_Items[write & (Size - 1)] = item;
		__sync_synchronize();
		m_Write = write + 1;

		return true;
	}

	bool Pop(T& outItem)
	{
		const uint32 read = m_Read;
		if (read == m_Write)
		{
			return false;
		}

		__sync_synchronize();
		outItem = m_Items[read & (Size - 1)];
		__sync_synchronize();
		m_Read = read + 1;

		return true;
	}
private:
	T m_Items[Size];
	volatile uint32 m_Read;
	volatile uint32 m_Write;
};

#endif // AUDIO_QUEUE_H
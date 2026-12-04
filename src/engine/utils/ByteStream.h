//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef BYTE_STREAM_H
#define BYTE_STREAM_H

#pragma once

#include "platform.h"
#include <string.h>

struct ByteReader_t
{
	const uint8* m_pData;
	int32 m_Size;
	int32 m_Offset;

	bool ReadUint32(uint32& outValue)
	{
		if (m_Offset + 4 > m_Size)
		{
			return false;
		}

		const uint8* pSrc = m_pData + m_Offset;
		outValue = uint32(pSrc[0]) |
			(uint32(pSrc[1]) << 8) |
			(uint32(pSrc[2]) << 16) |
			(uint32(pSrc[3]) << 24);
		m_Offset += 4;

		return true;
	}

	bool ReadFloat32(float32& outValue)
	{
		uint32 bits;
		if (!ReadUint32(bits))
		{
			return false;
		}

		memcpy(&outValue, &bits, sizeof(outValue));

		return true;
	}
};

struct ByteWriter_t
{
	uint8* m_pData;
	int32 m_Offset;

	void WriteUint32(uint32 value)
	{
		m_pData[m_Offset] = uint8(value);
		m_pData[m_Offset + 1] = uint8(value >> 8);
		m_pData[m_Offset + 2] = uint8(value >> 16);
		m_pData[m_Offset + 3] = uint8(value >> 24);
		m_Offset += 4;
	}

	void WriteFloat32(float32 value)
	{
		uint32 bits;
		memcpy(&bits, &value, sizeof(bits));
		WriteUint32(bits);
	}
};

#endif // BYTE_STREAM_H
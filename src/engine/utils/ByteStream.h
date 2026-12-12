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

	bool CanRead(int32 size) const
	{
		return size >= 0 && m_Offset >= 0 && m_Offset <= m_Size &&
			size <= m_Size - m_Offset;
	}

	bool Seek(int32 offset)
	{
		if (offset < 0 || offset > m_Size)
		{
			return false;
		}

		m_Offset = offset;

		return true;
	}

	bool ReadUint16(uint16& outValue)
	{
		if (!CanRead(2))
		{
			return false;
		}

		const uint8* pSrc = m_pData + m_Offset;
		outValue = uint16(pSrc[0]) | uint16(uint16(pSrc[1]) << 8);
		m_Offset += 2;

		return true;
	}

	bool ReadUint32(uint32& outValue)
	{
		if (!CanRead(4))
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

	bool ReadInt32(int32& outValue)
	{
		uint32 bits;
		if (!ReadUint32(bits))
		{
			return false;
		}

		outValue = static_cast<int32>(bits);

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

	bool ReadUint64(uint64& outValue)
	{
		if (!CanRead(8))
		{
			return false;
		}

		const uint8* pSrc = m_pData + m_Offset;
		uint64 value = 0;
		for (int32 i = 0; i < 8; i++)
		{
			value |= uint64(pSrc[i]) << (i * 8);
		}
		outValue = value;
		m_Offset += 8;

		return true;
	}

	bool ReadFloat64(float64& outValue)
	{
		uint64 bits;
		if (!ReadUint64(bits))
		{
			return false;
		}

		memcpy(&outValue, &bits, sizeof(outValue));

		return true;
	}

	bool ReadBytes(void* pOutData, int32 size)
	{
		if (!CanRead(size))
		{
			return false;
		}

		if (size > 0)
		{
			memcpy(pOutData, m_pData + m_Offset, size_t(size));
			m_Offset += size;
		}

		return true;
	}
};

struct ByteWriter_t
{
	uint8* m_pData;
	int32 m_Offset;

	bool Seek(int32 offset)
	{
		if (offset < 0)
		{
			return false;
		}

		m_Offset = offset;

		return true;
	}

	void WriteUint16(uint16 value)
	{
		m_pData[m_Offset] = uint8(value);
		m_pData[m_Offset + 1] = uint8(value >> 8);
		m_Offset += 2;
	}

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

	void WriteUint64(uint64 value)
	{
		for (int32 i = 0; i < 8; i++)
		{
			m_pData[m_Offset] = uint8(value >> (i * 8));
			m_Offset++;
		}
	}

	void WriteFloat64(float64 value)
	{
		uint64 bits;
		memcpy(&bits, &value, sizeof(bits));
		WriteUint64(bits);
	}

	void WriteBytes(const void* pData, int32 size)
	{
		if (size <= 0)
		{
			return;
		}

		memcpy(m_pData + m_Offset, pData, size_t(size));
		m_Offset += size;
	}

	void WriteZeros(int32 size)
	{
		if (size <= 0)
		{
			return;
		}

		memset(m_pData + m_Offset, 0, size_t(size));
		m_Offset += size;
	}
};

#endif // BYTE_STREAM_H
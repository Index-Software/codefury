//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODEL_SERIALIZER_H
#define MODEL_SERIALIZER_H

#pragma once

#include "utils/UtlVector.h"

struct ModelData_t;

struct IModelRangeReader
{
	virtual ~IModelRangeReader()
	{
	}

	virtual bool ReadRange(
		uint32 offset,
		uint8* pOutData,
		int32 size) const = 0;
	virtual int32 GetSize() const = 0;
};

class CModelSerializer
{
public:
	static bool Serialize(
		const ModelData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		ModelData_t& outData);
	static bool Deserialize(
		const IModelRangeReader& reader,
		int32 firstLod,
		ModelData_t& outData);
};

#endif // MODEL_SERIALIZER_H
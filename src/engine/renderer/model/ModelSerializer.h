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

class CModelSerializer
{
public:
	static bool Serialize(
		const ModelData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		ModelData_t& outData);
};

#endif // MODEL_SERIALIZER_H
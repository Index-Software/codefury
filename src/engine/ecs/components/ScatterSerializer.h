//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCATTER_SERIALIZER_H
#define SCATTER_SERIALIZER_H

#pragma once

#include "utils/UtlVector.h"

struct ScatterData_t;

class CScatterSerializer
{
public:
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		ScatterData_t& outData);
	static bool LoadFromFile(
		const char* pPath,
		ScatterData_t& outData);
};

#endif // SCATTER_SERIALIZER_H
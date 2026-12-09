//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MATERIAL_SERIALIZER_H
#define MATERIAL_SERIALIZER_H

#pragma once

#include "utils/UtlVector.h"

struct MaterialData_t;

class CMaterialSerializer
{
public:
	static bool Serialize(
		const MaterialData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		MaterialData_t& outData);
};

#endif // MATERIAL_SERIALIZER_H
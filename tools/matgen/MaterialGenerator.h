//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MATERIAL_GENERATOR_H
#define MATERIAL_GENERATOR_H

#pragma once

struct MaterialData_t;
class CFixedString;

class CMaterialGenerator
{
public:
	static bool Generate(
		const char* pPath,
		const char* pContentRoot,
		MaterialData_t& outData,
		CFixedString& outError);
};

#endif // MATERIAL_GENERATOR_H
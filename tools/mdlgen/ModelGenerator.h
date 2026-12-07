//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODEL_GENERATOR_H
#define MODEL_GENERATOR_H

#pragma once

struct ModelData_t;
class CFixedString;

class CModelGenerator
{
public:
	static bool Generate(
		const char* pPath,
		ModelData_t& outData,
		CFixedString& outError);
};

#endif // MODEL_GENERATOR_H
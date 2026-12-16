//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef UI_GENERATOR_H
#define UI_GENERATOR_H

#pragma once

class CFixedString;

class CUIGenerator
{
public:
	static bool Generate(
		const char* pInputPath,
		const char* pOutputPath,
		const char* pAssetsDbPath,
		CFixedString& outError);
};

#endif // UI_GENERATOR_H
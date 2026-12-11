//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENE_GENERATOR_H
#define SCENE_GENERATOR_H

#pragma once

struct SceneData_t;
class CFixedString;

class CSceneGenerator
{
public:
	static bool Generate(
		const char* pPath,
		SceneData_t& outData,
		CFixedString& outError);
};

#endif // SCENE_GENERATOR_H
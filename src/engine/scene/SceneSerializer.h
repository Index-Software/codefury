//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENE_SERIALIZER_H
#define SCENE_SERIALIZER_H

#pragma once

#include "scene/SceneData.h"

class CSceneSerializer
{
public:
	static bool Serialize(
		const SceneData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		SceneData_t& outScene);
};

#endif // SCENE_SERIALIZER_H
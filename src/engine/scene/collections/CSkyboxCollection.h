//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENESKYBOXMANAGER_H
#define SCENESKYBOXMANAGER_H

#pragma once

#include "scene/collections/SceneCollectionContext_t.h"

class CSkyboxCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // SCENESKYBOXMANAGER_H
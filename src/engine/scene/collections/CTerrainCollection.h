//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENETERRAINMANAGER_H
#define SCENETERRAINMANAGER_H

#pragma once

#include "scene/collections/SceneCollectionContext_t.h"

class CTerrainCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // SCENETERRAINMANAGER_H
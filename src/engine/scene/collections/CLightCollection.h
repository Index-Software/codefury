//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENELIGHTMANAGER_H
#define SCENELIGHTMANAGER_H

#pragma once

#include "scene/collections/SceneCollectionContext_t.h"

class CLightCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // SCENELIGHTMANAGER_H
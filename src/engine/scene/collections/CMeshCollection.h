//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENEMESHMANAGER_H
#define SCENEMESHMANAGER_H

#pragma once

#include "scene/collections/SceneCollectionContext_t.h"

class CMeshCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // SCENEMESHMANAGER_H
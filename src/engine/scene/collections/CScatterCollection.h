//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENESCATTERMANAGER_H
#define SCENESCATTERMANAGER_H

#pragma once

#include "scene/collections/SceneCollectionContext_t.h"

class CScatterCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // SCENESCATTERMANAGER_H
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CLIGHTCOLLECTION_H
#define CLIGHTCOLLECTION_H

#pragma once

#include "scene/collections/SceneCollectionContext.h"

class CLightCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // CLIGHTCOLLECTION_H
//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CMESHCOLLECTION_H
#define CMESHCOLLECTION_H

#pragma once

#include "scene/collections/SceneCollectionContext.h"

class CMeshCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // CMESHCOLLECTION_H
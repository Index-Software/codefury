//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CVOLUMECOLLECTION_H
#define CVOLUMECOLLECTION_H

#pragma once

#include "scene/collections/SceneCollectionContext.h"

class CVolumeCollection
{
public:
	static void Collect(SceneCollectionContext_t& context);
};

#endif // CVOLUMECOLLECTION_H
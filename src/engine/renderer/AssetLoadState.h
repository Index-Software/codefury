//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ASSET_LOAD_STATE_H
#define ASSET_LOAD_STATE_H

#pragma once

struct AssetLoadState_t
{
	enum Enum
	{
		Unloaded,
		Loading,
		Loaded,
		Failed
	};
};

#endif // ASSET_LOAD_STATE_H
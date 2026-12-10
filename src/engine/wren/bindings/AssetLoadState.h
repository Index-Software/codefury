//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ASSET_LOAD_STATE_BINDINGS_H
#define ASSET_LOAD_STATE_BINDINGS_H

#pragma once

#ifdef WREN_BIND_CODEGEN

#include "platform.h"
#include "WrenBind.h"

struct AssetLoadState_t
{
	static int32 GetUnloaded() WREN_BIND_STATIC("Unloaded=Unloaded");
	static int32 GetLoading() WREN_BIND_STATIC("Loading=Loading");
	static int32 GetLoaded() WREN_BIND_STATIC("Loaded=Loaded");
	static int32 GetFailed() WREN_BIND_STATIC("Failed=Failed");
};

#else // WREN_BIND_CODEGEN

#include "renderer/AssetLoadState.h"

#endif // !WREN_BIND_CODEGEN

#endif // ASSET_LOAD_STATE_BINDINGS_H
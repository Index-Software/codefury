//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SOUND_LOAD_STATE_H
#define SOUND_LOAD_STATE_H

#pragma once

#ifdef WREN_BIND_CODEGEN

#include "platform.h"
#include "WrenBind.h"

struct SoundLoadState_t
{
	static int32 GetUnloaded() WREN_BIND_STATIC("Unloaded=Unloaded");
	static int32 GetLoading() WREN_BIND_STATIC("Loading=Loading");
	static int32 GetLoaded() WREN_BIND_STATIC("Loaded=Loaded");
	static int32 GetFailed() WREN_BIND_STATIC("Failed=Failed");
};

#else // WREN_BIND_CODEGEN

#include "audio/Sound.h"

#endif // !WREN_BIND_CODEGEN

#endif // SOUND_LOAD_STATE_H
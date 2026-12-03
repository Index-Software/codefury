//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ANTIALIASING_MODE_H
#define ANTIALIASING_MODE_H

#pragma once

#ifdef WREN_BIND_CODEGEN

#include "platform.h"
#include "WrenBind.h"

struct AntialiasingMode_t
{
	static int32 GetNone() WREN_BIND_STATIC("None=None");
	static int32 GetFastApproximateAntialiasing() WREN_BIND_STATIC(
		"FastApproximateAntialiasing=FastApproximateAntialiasing");
	static int32 GetSubpixelMorphologicalAntialiasing() WREN_BIND_STATIC(
		"SubpixelMorphologicalAntialiasing=SubpixelMorphologicalAntialiasing");
};

#endif // WREN_BIND_CODEGEN

#endif // ANTIALIASING_MODE_H
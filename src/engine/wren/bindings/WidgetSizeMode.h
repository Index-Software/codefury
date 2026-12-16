//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef WIDGET_SIZE_MODE_H
#define WIDGET_SIZE_MODE_H

#pragma once

#ifdef WREN_BIND_CODEGEN

#include "platform.h"
#include "WrenBind.h"

struct WidgetSizeMode_t
{
	static int32 GetReference() WREN_BIND_STATIC("Reference=Reference");
	static int32 GetExactPixels() WREN_BIND_STATIC("ExactPixels=ExactPixels");
	static int32 GetFitContent() WREN_BIND_STATIC("FitContent=FitContent");
};

#endif // WREN_BIND_CODEGEN

#endif // WIDGET_SIZE_MODE_H
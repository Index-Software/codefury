//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CONSOLE_H
#define CONSOLE_H

#pragma once

#include "platform.h"
#include "WrenBind.h"

class CConsole
{
public:
	static void Execute(const char* pLine) WREN_BIND_STATIC("execute(_)");
};

#endif // CONSOLE_H

//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef DBG_H
#define DBG_H

#pragma once

#include "platform.h"
#include <stdio.h>
#include <stdlib.h>

void Msg(const char* pFormat, ...) __attribute__((format(printf, 1, 2)));
void Warning(const char* pFormat, ...) __attribute__((format(printf, 1, 2)));
void Error(const char* pFormat, ...) __attribute__((format(printf, 1, 2)));

// Assert
#ifndef NDEBUG

	#define Assert(x) \
		do { \
			if (!(x)) { \
				printf("[ASSERT] %s, line %d: %s\n", \
					__FILE__, __LINE__, #x); \
				fflush(stdout); \
			} \
		} while (0)

	#define AssertMsg(x, msg) \
		do { \
			if (!(x)) { \
				printf("[ASSERT] %s, line %d: %s - %s\n", \
					__FILE__, __LINE__, #x, msg); \
				fflush(stdout); \
			} \
		} while (0)

	#define AssertFatal(x) \
		do { \
			if (!(x)) { \
				printf("[FATAL ASSERT] %s, line %d: %s\n", \
					__FILE__, __LINE__, #x); \
				fflush(stdout); \
				abort(); \
			} \
		} while (0)

#else // !NDEBUG
	#define Assert(x) do { } while (0)
	#define AssertMsg(x, msg) do { } while (0)
	#define AssertFatal(x) do { if (!(x)) abort(); } while (0)
#endif // NDEBUG

#ifndef NDEBUG
	#define DebugMsg(...) \
		do { printf("[DEBUG] "); printf(__VA_ARGS__); } while (0)
#else // !NDEBUG
	#define DebugMsg(...) do { } while (0)
#endif // NDEBUG

// Pointer validation
#define IsValidPtr(p) ((p) != CF_NULL)
#define ValidatePtr(p) AssertMsg(IsValidPtr(p), "Invalid pointer: " #p)

#endif // DBG_H
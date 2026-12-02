//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef THREAD_NATIVE_H
#define THREAD_NATIVE_H

#pragma once

#include "platform.h"

#ifdef PLATFORM_PS3
#include <sys/mutex.h>
#include <sys/cond.h>
#include <sys/thread.h>

typedef sys_ppu_thread_t NativeThread;
typedef sys_mutex_t NativeMutex;
typedef sys_cond_t NativeCond;
#else // PLATFORM_PS3
#include <pthread.h>

typedef pthread_t NativeThread;
typedef pthread_mutex_t NativeMutex;
typedef pthread_cond_t NativeCond;
#endif // !PLATFORM_PS3

#endif // THREAD_NATIVE_H
// Copyright 2015 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include <cassert>

#define ASSERT(condition) assert(condition)
#define ASSERT_MSG(type, condition, ...) assert(condition)
#define DEBUG_ASSERT(condition) assert(condition)

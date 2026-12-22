// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include "Common/CommonTypes.h"

namespace CoreTiming
{
class CoreTimingManager
{
public:
  void ForceExceptionCheck(s64) {}
};
}  // namespace CoreTiming

// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include "Common/CommonTypes.h"

namespace SystemTimers
{
class SystemTimersManager
{
public:
  u64 GetFakeTimeBase() const { return 0; }
};
}  // namespace SystemTimers

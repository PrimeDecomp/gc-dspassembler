// Copyright 2020 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include "Core/CoreTiming.h"
#include "Core/HW/SystemTimers.h"

namespace Core
{
class System
{
public:
  static System& GetInstance()
  {
    static System s_instance;
    return s_instance;
  }
  SystemTimers::SystemTimersManager& GetSystemTimers() { return m_system_timers; }
  CoreTiming::CoreTimingManager& GetCoreTiming() { return m_core_timing; }

private:
  SystemTimers::SystemTimersManager m_system_timers;
  CoreTiming::CoreTimingManager m_core_timing;
};
}  // namespace Core

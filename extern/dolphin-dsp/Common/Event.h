// Copyright 2014 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

namespace Common
{
class Event
{
public:
  void Set() {}
  void Wait() {}
};
}  // namespace Common

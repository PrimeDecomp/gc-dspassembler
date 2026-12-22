// Copyright 2009 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include "Common/CommonTypes.h"

namespace DSP
{
class DSPBreakpoints
{
public:
  bool IsAddressBreakPoint(u32) { return false; }
};
}  // namespace DSP

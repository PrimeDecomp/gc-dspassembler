// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include <algorithm>
#include <limits>

#include "Common/CommonTypes.h"

namespace MathUtil
{
template <typename Dest>
constexpr Dest SaturatingCast(s64 value)
{
  return static_cast<Dest>(
      std::clamp<s64>(value, std::numeric_limits<Dest>::min(), std::numeric_limits<Dest>::max()));
}
}  // namespace MathUtil

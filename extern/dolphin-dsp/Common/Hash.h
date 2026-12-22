// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include <cstddef>

#include "Common/CommonTypes.h"

namespace Common
{
inline u32 HashAdler32(const u8* data, std::size_t len)
{
  u32 a = 1;
  u32 b = 0;
  for (std::size_t i = 0; i < len; ++i)
  {
    a = (a + data[i]) % 65521;
    b = (b + a) % 65521;
  }
  return b << 16 | a;
}
}  // namespace Common

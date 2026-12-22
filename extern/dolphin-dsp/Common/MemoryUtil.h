// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include <cstddef>
#include <cstdlib>

namespace Common
{
inline void* AllocateMemoryPages(std::size_t size)
{
  return std::calloc(size, 1);
}
inline bool FreeMemoryPages(void* ptr, std::size_t)
{
  std::free(ptr);
  return true;
}
inline bool WriteProtectMemory(void*, std::size_t, bool = false)
{
  return true;
}
inline bool UnWriteProtectMemory(void*, std::size_t, bool = false)
{
  return true;
}
}  // namespace Common

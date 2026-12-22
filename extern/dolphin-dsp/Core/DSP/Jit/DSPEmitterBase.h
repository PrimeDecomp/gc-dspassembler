// Copyright 2018 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include <memory>

#include "Common/CommonTypes.h"

namespace DSP
{
class DSPCore;
}

namespace DSP::JIT
{
class DSPEmitter
{
public:
  virtual ~DSPEmitter() = default;

  virtual u16 RunCycles(u16 cycles) = 0;
  virtual void ClearIRAM() = 0;

};

// There is no recompiler here.
inline std::unique_ptr<DSPEmitter> CreateDSPEmitter(DSPCore&)
{
  return nullptr;
}
}  // namespace DSP::JIT

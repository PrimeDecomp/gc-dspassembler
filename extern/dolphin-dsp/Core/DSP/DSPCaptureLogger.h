// Copyright 2014 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include "Common/CommonTypes.h"

namespace DSP
{
class DSPCaptureLogger
{
public:
  virtual ~DSPCaptureLogger() = default;
  virtual void LogIFXRead(u16 address, u16 read_value) = 0;
  virtual void LogIFXWrite(u16 address, u16 written_value) = 0;
  virtual void LogDMA(u16 control, u32 gc_address, u16 dsp_address, u16 length, const u8* data) = 0;
};

class DefaultDSPCaptureLogger : public DSPCaptureLogger
{
public:
  void LogIFXRead(u16, u16) override {}
  void LogIFXWrite(u16, u16) override {}
  void LogDMA(u16, u32, u16, u16, const u8*) override {}
};
}  // namespace DSP

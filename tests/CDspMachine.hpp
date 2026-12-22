// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace DSP {
class DSPCore;
struct SDSP;
} // namespace DSP

// A DSP with its memories, run by Dolphin's interpreter. Only one can exist at a time.
class CDspMachine {
  std::unique_ptr< DSP::DSPCore > mCore;

public:
  static constexpr std::size_t kProgramWords = 0x1000;

  std::vector< std::uint8_t > mMainMemory;
  std::vector< std::uint8_t > mAudioMemory;

  CDspMachine(std::span< const std::uint16_t > rom, std::span< const std::uint16_t > coefficients);
  ~CDspMachine();
  CDspMachine(const CDspMachine&) = delete;
  CDspMachine& operator=(const CDspMachine&) = delete;

  DSP::SDSP& State();
  void Load(std::span< const std::uint16_t > program);
  // Finds the ends of loops, which the interpreter needs to run them.
  void Analyze();
  // TIMING: runs one instruction however long it takes on hardware, and a DMA transfer takes no
  // time. SOpcode::mCycles and SDSP::DDMAIn have the measured times. One DSP cycle is 6 CPU cycles
  // (81 to 486 MHz, or 121.5 to 729 MHz on the Wii) and half a tick of the CPU's time base, which
  // runs at a quarter of the bus clock (750CL manual, 2.3.5.1).
  void Step();
  bool IsHalted();

  std::uint32_t Read32(std::uint32_t address) const;
  void Write32(std::uint32_t address, std::uint32_t value);
};

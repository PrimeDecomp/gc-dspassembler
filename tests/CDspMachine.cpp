// SPDX-License-Identifier: GPL-2.0-or-later

#include "CDspMachine.hpp"

#include "Core/DSP/DSPCore.h"
#include "Core/DSP/DSPHost.h"
#include "Core/DSP/DSPTables.h"
#include "Core/DSP/Interpreter/DSPInterpreter.h"

#include <algorithm>
#include <cassert>

namespace {

constexpr std::size_t kMainMemorySize = 0x100000;
constexpr std::size_t kAudioMemorySize = 0x100000;

CDspMachine* sMachine = nullptr;

} // namespace

// What Dolphin's interpreter asks of the rest of the console. Addresses wrap around.
namespace DSP::Host {

u8 ReadHostMemory(u32 addr) { return sMachine->mAudioMemory[addr % kAudioMemorySize]; }
void WriteHostMemory(u8 value, u32 addr) {
  sMachine->mAudioMemory[addr % kAudioMemorySize] = value;
}
void DMAToDSP(u16* dst, u32 addr, u32 size) {
  for (u32 i = 0; i < size / 2; ++i) {
    const u32 from = (addr + i * 2) % kMainMemorySize & ~1u;
    dst[i] = static_cast< u16 >(sMachine->mMainMemory[from] << 8 | sMachine->mMainMemory[from + 1]);
  }
}
void DMAFromDSP(const u16* src, u32 addr, u32 size) {
  for (u32 i = 0; i < size / 2; ++i) {
    const u32 to = (addr + i * 2) % kMainMemorySize & ~1u;
    sMachine->mMainMemory[to] = static_cast< u8 >(src[i] >> 8);
    sMachine->mMainMemory[to + 1] = static_cast< u8 >(src[i]);
  }
}
void OSD_AddMessage(std::string, u32) {}
bool OnThread() { return false; }
bool IsWiiHost() { return false; }
void InterruptRequest() {}
void CodeLoaded(DSPCore& dsp, u32, std::size_t) {
  dsp.DSPState().GetAnalyzer().Analyze(dsp.DSPState());
}
void CodeLoaded(DSPCore& dsp, const u8*, std::size_t) { CodeLoaded(dsp, 0u, 0); }

} // namespace DSP::Host

CDspMachine::CDspMachine(std::span< const std::uint16_t > rom,
                         std::span< const std::uint16_t > coefficients)
: mCore(std::make_unique< DSP::DSPCore >())
, mMainMemory(kMainMemorySize)
, mAudioMemory(kAudioMemorySize) {
  assert(!sMachine);
  DSP::InitInstructionTable();
  sMachine = this;
  DSP::DSPInitOptions options;
  options.core_type = DSP::DSPInitOptions::CoreType::Interpreter;
  std::ranges::copy(rom.first(std::min(rom.size(), options.irom_contents.size())),
                    options.irom_contents.begin());
  std::ranges::copy(coefficients.first(std::min(coefficients.size(), options.coef_contents.size())),
                    options.coef_contents.begin());
  mCore->Initialize(options);
}

CDspMachine::~CDspMachine() {
  mCore->Shutdown();
  sMachine = nullptr;
}

DSP::SDSP& CDspMachine::State() { return mCore->DSPState(); }

void CDspMachine::Load(std::span< const std::uint16_t > program) {
  DSP::SDSP& state = State();
  std::fill_n(state.iram, kProgramWords, std::uint16_t{0x0021});
  std::copy_n(program.begin(), std::min(program.size(), kProgramWords), state.iram);
  state.control_reg = 0;
  state.exceptions = 0;
}

void CDspMachine::Analyze() { State().GetAnalyzer().Analyze(State()); }
void CDspMachine::Step() { mCore->GetInterpreter().Step(); }
bool CDspMachine::IsHalted() { return (State().control_reg & DSP::CR_HALT) != 0; }

std::uint32_t CDspMachine::Read32(std::uint32_t address) const {
  std::uint32_t value = 0;
  for (std::uint32_t i = 0; i < 4; ++i) {
    value = value << 8 | mMainMemory.at(address + i);
  }

  return value;
}

void CDspMachine::Write32(std::uint32_t address, std::uint32_t value) {
  for (std::uint32_t i = 0; i < 4; ++i) {
    mMainMemory.at(address + i) = static_cast< std::uint8_t >(value >> (24 - i * 8));
  }
}

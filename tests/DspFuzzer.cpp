// SPDX-License-Identifier: GPL-2.0-or-later
//
// Checks what gc-dspassembler says about programs against running them in Dolphin's interpreter.

#include "CDspMachine.hpp"
#include "DspAssembler/Assembler.hpp"
#include "DspAssembler/CodeFlow.hpp"
#include "DspAssembler/Disassembler.hpp"

#include "Core/DSP/DSPCore.h"
#include "Core/DSP/DSPTables.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <bit>
#include <format>
#include <fstream>
#include <iterator>
#include <print>
#include <random>
#include <ranges>
#include <set>
#include <string>

namespace {

using Words = std::vector< std::uint16_t >;

constexpr int kMaxReports = 25;
constexpr std::uint16_t kDefaultEntry = 0x10;

int sFailures = 0;
std::mt19937 sRandom;

void Report(const std::string& message) {
  if (++sFailures <= kMaxReports) {
    std::println("FAILED: {}", message);
  }
}

int Random(int min, int max) { return std::uniform_int_distribution(min, max)(sRandom); }
std::uint16_t RandomWord() { return static_cast< std::uint16_t >(Random(0, 0xffff)); }

std::string FullName(const dsp::SInstruction& in) {
  return in.mParallel ? in.mOp->mName + "'" + in.mParallel->mName : in.mOp->mName;
}

// Both must see the same instruction in every word.
void CheckDecoder() {
  for (int i = 0; i < 0x10000; ++i) {
    const auto word = static_cast< std::uint16_t >(i);
    const dsp::SInstruction ours = dsp::Decode(Words{word, 0}, 0);
    const DSP::DSPOPCTemplate* theirs = DSP::GetOpTemplate(word);
    std::string name = theirs == &DSP::cw ? "" : theirs->name;
    const int parallelBits = word >> 12 == 3 ? 0x7f : 0xff;
    if (theirs->extended && (word & parallelBits) != 0) { // zero is no parallel operation
      name += std::string("'") + DSP::GetExtOpTemplate(word)->name;
    }

    const std::string ourName = ours.mOp ? FullName(ours) : "";
    if (ourName != name || (ours.mOp && ours.Size() != theirs->size)) {
      Report(std::format("{:04x} is '{}', Dolphin has '{}'", word, ourName, name));
    }
  }
}

void Randomize(DSP::SDSP& state) {
  for (int i = 0; i < 4; ++i) {
    state.r.ar[i] = static_cast< std::uint16_t >(Random(0, 0x0fff));
    state.r.ix[i] = static_cast< std::uint16_t >(Random(-4, 4));
    state.r.wr[i] = Random(0, 1) ? 0xffff : static_cast< std::uint16_t >(Random(1, 0xff));
    state.r.st[i] = RandomWord();
    state.reg_stack_ptrs[i] = static_cast< std::uint8_t >(Random(0, 31));
    for (auto& entry : state.reg_stacks[i]) {
      entry = RandomWord();
    }
  }

  state.r.cr = 0;
  state.r.sr = RandomWord();
  state.r.prod.val = static_cast< std::uint64_t >(RandomWord()) << 48 |
                     static_cast< std::uint64_t >(Random(0, 0xff)) << 32 |
                     static_cast< std::uint64_t >(RandomWord()) << 16 | RandomWord();
  for (int i = 0; i < 2; ++i) {
    state.r.ax[i].val = static_cast< std::uint32_t >(RandomWord()) << 16 | RandomWord();
    state.r.ac[i].l = RandomWord();
    state.r.ac[i].m = RandomWord();
    state.r.ac[i].h = static_cast< std::uint32_t >(Random(-0x80, 0x7f));
  }
}

std::array< std::uint16_t, 32 > Registers(const DSP::SDSP& state) {
  std::array< std::uint16_t, 32 > registers{};
  for (std::size_t i = 0; i < registers.size(); ++i) {
    registers[i] = state.ReadRegister(i);
  }

  return registers;
}

// Where the instruction can lead to, according to its operands and the state it runs in.
std::set< int > PossibleNext(const dsp::SInstruction& in, std::span< const std::uint16_t > code,
                             int pc, const std::array< std::uint16_t, 32 >& registers) {
  const std::string_view name = in.mOp->mName;
  const int following = pc + in.Size();
  const int skipped = following + dsp::Decode(code, static_cast< std::size_t >(following)).Size();
  if (name == "HALT") {
    return {pc};
  }

  if (name.starts_with("IF") || name.starts_with("LOOP")) {
    return {following, skipped};
  }

  std::set< int > next;
  if (name != "JMP" && name != "JMPR" && name != "CALL" && name != "CALLR" && name != "RET" &&
      name != "RTI") {
    next.insert(following);
  }

  if (name.starts_with("RET") || name.starts_with("RTI")) {
    next.insert(registers[dsp::kR_ST0]);
  }

  for (std::size_t i = 0; i < in.mOp->mOperands.size(); ++i) {
    if (name.starts_with("BLOOP") && i == 1) {
      const auto last = static_cast< std::size_t >(in.Value(i));
      next.insert(in.Value(i) +
                  (last < code.size() ? static_cast< int >(dsp::Decode(code, last).Size()) : 1));
    } else if (in.mOp->mOperands[i].mKind == dsp::EOperandKind::Target) {
      next.insert(in.Value(i));
    } else if (name.starts_with("J") || name.starts_with("CALLR")) {
      next.insert(registers[static_cast< std::size_t >(in.Value(i))]);
    }
  }

  return next;
}

// Runs every instruction alone from random states. It must go where its operands say, and change
// only the registers it is said to write.
void CheckInstructions(CDspMachine& machine, int rounds) {
  constexpr int kPc = 0x100;
  DSP::SDSP& state = machine.State();

  for (int round = 0; round < rounds; ++round) {
    for (int i = 0; i < 0x10000; ++i) {
      const auto word = static_cast< std::uint16_t >(i);
      Words code(CDspMachine::kProgramWords, 0);
      code[kPc] = word;
      code[kPc + 1] = static_cast< std::uint16_t >(Random(0x200, 0xeff));
      code[kPc + 2] = RandomWord();
      const dsp::SInstruction in = dsp::Decode(code, kPc);
      // Starting a transfer with a random length is an error that ends Dolphin.
      if (!in.mOp || (in.mOp->mName == "SI" && (word & 0xff) == 0xcb)) {
        continue;
      }

      machine.Load(code);
      Randomize(state);
      state.pc = kPc;
      const auto before = Registers(state);
      machine.Step();
      const auto after = Registers(state);

      const auto next = PossibleNext(in, code, kPc, before);
      if (!next.contains(state.pc)) {
        Report(std::format("{:04x} {} goes to {:04x}", word, FullName(in), state.pc));
      }

      const auto written = dsp::WrittenRegisters(in);
      for (std::size_t reg = 0; reg < before.size(); ++reg) {
        if (before[reg] != after[reg] && !written[reg] && reg != dsp::kR_SR) {
          Report(std::format("{:04x} {} also writes ${}", word, FullName(in),
                             dsp::RegisterName(static_cast< int >(reg))));
        }
      }
    }
  }
}

bool IsHarmless(const dsp::SInstruction& in) {
  const std::string_view parallel =
      in.mParallel ? std::string_view(in.mParallel->mName) : std::string_view();
  return in.mOp && in.mWords[0] >= 0x3000 && !parallel.starts_with("S") &&
         !parallel.starts_with("LS");
}

// Builds a program that jumps through a table, with its parts in random order.
void CheckRandomProgram(CDspMachine& machine) {
  constexpr int kCommands = 0x200; // in data memory
  const int entries = Random(1, 24);
  std::vector< std::string > parts;
  std::string table = "table:\n";
  for (int i = 0; i < entries; ++i) {
    std::string handler = std::format("handler{}:\n", i);
    for (int count = Random(0, 12); count > 0; --count) {
      const Words word{RandomWord()};
      if (IsHarmless(dsp::Decode(word, 0))) {
        handler += std::format("  cw 0x{:04x}\n", word[0]);
      }
    }

    if (Random(0, 3) == 0) {
      handler += std::format("  bloopi #{}, end{}\n  nx\nend{}:\n  nx\n", Random(1, 4), i, i);
    }

    handler += i == 0 ? "  halt\n" : "  jmp next\n";
    parts.push_back(handler);
    table += std::format("  cw handler{}\n", i);
  }

  parts.push_back(table);
  std::string dispatch = "next:\n  clr $ACC0\n  clr $ACC1\n  set16\n  lr $AR0, @0x0100\n"
                         "  lrri $AC0.M, @$AR0\n  sr @0x0100, $AR0\n";
  switch (Random(0, 2)) {
  case 0:
    dispatch += "  lri $AC1.M, #table\n  add $ACC0, $ACC1\n  mrr $AR3, $AC0.M\n";
    break;
  case 1:
    dispatch += "  addi $AC0.M, #table\n  mrr $AR3, $AC0.M\n";
    break;
  default:
    dispatch += "  mrr $IX3, $AC0.M\n  lri $AR3, #table\n  addarn $AR3, $IX3\n";
    break;
  }

  dispatch += Random(0, 1) ? "  ilrr $AC1.M, @$AR3\n  mrr $AR3, $AC1.M\n  jmpr $AR3\n"
                           : "  ilrri $AC0.M, @$AR3\n  mrr $AR1, $AC0.M\n  jmpr $AR1\n";
  parts.push_back(dispatch);
  std::ranges::shuffle(parts, sRandom);
  std::string source = "  jmp next\n";
  for (const std::string& part : parts) {
    source += part;
  }

  const dsp::SAssembly assembly = dsp::Assemble("random", source);
  if (!assembly.mOk) {
    Report("does not assemble:\n" + source);
    return;
  }

  const Words& code = assembly.mCode;
  const dsp::SCodeFlow flow = dsp::TraceCodeFlow(code);
  if (flow.mTables.size() != 1 ||
      flow.mTables[0].mEnd - flow.mTables[0].mStart != static_cast< std::size_t >(entries)) {
    Report(std::format("the table of {} entries is not found:\n{}", entries, source));
    return;
  }

  if (dsp::Assemble("again", dsp::Disassemble(code)).mCode != code) {
    Report("changes in a round trip:\n" + source);
    return;
  }

  machine.Load(code);
  machine.Analyze();
  DSP::SDSP& state = machine.State();
  Randomize(state);
  std::ranges::fill(state.r.wr, std::uint16_t{0xffff});
  std::ranges::fill(state.reg_stack_ptrs, std::uint8_t{0});
  std::ranges::fill(state.r.st, std::uint16_t{0});
  state.r.sr = 0;
  state.pc = 0;
  const int commands = Random(1, 40);
  state.dram[0x100] = kCommands;
  for (int i = 0; i < commands; ++i) {
    state.dram[kCommands + i] =
        static_cast< std::uint16_t >(entries > 1 ? Random(1, entries - 1) : 0);
  }

  state.dram[kCommands + commands] = 0;
  for (int steps = 0; steps < 20000 && !machine.IsHalted(); ++steps) {
    if (state.pc >= code.size() || !flow.mInstructions[state.pc]) {
      Report(std::format("runs {:04x}, which is not found:\n{}", state.pc, source));
      return;
    }

    machine.Step();
  }

  if (!machine.IsHalted()) {
    Report("does not end:\n" + source);
  }
}

Words ReadWords(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  const std::string bytes(std::istreambuf_iterator< char >(in), {});
  Words words(bytes.size() / 2);
  for (std::size_t i = 0; i < words.size(); ++i) {
    words[i] = static_cast< std::uint16_t >(static_cast< std::uint8_t >(bytes[i * 2]) << 8 |
                                            static_cast< std::uint8_t >(bytes[i * 2 + 1]));
  }

  return words;
}

// Runs a program of the SDK the way the CPU does: it sends mails, and waits for the last answer.
// Returns the addresses that ran.
std::set< int > RunProgram(CDspMachine& machine, std::string_view name, const Words& code,
                           std::span< const std::uint32_t > mails) {
  constexpr std::uint32_t kDone = 0xdcd10003;
  constexpr int kMaxSteps = 5'000'000;
  std::set< int > ran;
  machine.Load(code);
  machine.Analyze();
  DSP::SDSP& state = machine.State();
  state.InitializeIFX();
  state.pc = kDefaultEntry;
  std::ranges::fill(state.r.wr, std::uint16_t{0xffff});
  std::ranges::fill(state.reg_stack_ptrs, std::uint8_t{0});

  std::size_t sent = 0;
  for (int steps = 0; steps < kMaxSteps && !machine.IsHalted(); ++steps) {
    if (state.PeekMailbox(DSP::Mailbox::DSP) & 0x80000000) {
      const std::uint32_t mail = state.PeekMailbox(DSP::Mailbox::DSP);
      state.ReadMailboxLow(DSP::Mailbox::DSP);
      if (mail == kDone) {
        return ran;
      }
    }

    if (sent < mails.size() && !(state.PeekMailbox(DSP::Mailbox::CPU) & 0x80000000)) {
      state.WriteMailboxHigh(DSP::Mailbox::CPU, static_cast< std::uint16_t >(mails[sent] >> 16));
      state.WriteMailboxLow(DSP::Mailbox::CPU, static_cast< std::uint16_t >(mails[sent]));
      ++sent;
    }

    if (state.pc < CDspMachine::kProgramWords) {
      ran.insert(state.pc);
    }

    machine.Step();
  }

  Report(std::format("{} does not finish: it is at {:04x}", name, state.pc));
  return ran;
}

void CheckCoverage(std::string_view name, const Words& code, const std::set< int >& ran) {
  const dsp::SCodeFlow flow = dsp::TraceCodeFlow(code);
  for (const int address : ran) {
    if (static_cast< std::size_t >(address) >= code.size() ||
        !flow.mInstructions[static_cast< std::size_t >(address)]) {
      Report(std::format("{} runs {:04x}, which is not found", name, address));
    }
  }

  if (dsp::Assemble("again", dsp::Disassemble(code)).mCode != code) {
    Report(std::format("{} changes in a round trip", name));
  }

  std::println("{}: ran {} of the {} instructions found", name, ran.size(),
               std::ranges::count(flow.mInstructions, true));
}

constexpr std::uint32_t kParameters = 0x1000;
constexpr std::uint32_t kInput = 0x2000;
constexpr std::uint32_t kOutput = 0x3000;

// Computes the answer to a memory card's challenge. The calculation itself is in Nintendo's ROM,
// and not in Dolphin's free replacement.
void CheckCard(CDspMachine& machine, const Words& code, int rounds) {
  std::set< int > ran;
  std::set< std::uint32_t > answers;
  for (int i = 0; i < rounds; ++i) {
    machine.Write32(kInput, static_cast< std::uint32_t >(sRandom()));
    machine.Write32(kInput + 4, static_cast< std::uint32_t >(sRandom()));
    machine.Write32(kParameters, kInput);
    machine.Write32(kParameters + 4, 8);
    machine.Write32(kParameters + 8, 0);
    machine.Write32(kParameters + 12, kOutput);
    ran.merge(RunProgram(machine, "card", code, std::array{0xff000000u, kParameters}));
    answers.insert(machine.Read32(kOutput));
  }

  if (rounds > 1 && answers.size() == 1) {
    std::println("note: this ROM does not have the calculation that card uses");
  }

  CheckCoverage("card", code, ran);
}

// Computes the key for sending a program to a Game Boy Advance.
void CheckGba(CDspMachine& machine, const Words& code, int rounds) {
  constexpr std::uint32_t kKeyMask = 0x6f646573; // from Dolphin's ProcessGBACrypto
  std::set< int > ran;
  for (int i = 0; i < rounds; ++i) {
    const auto challenge = static_cast< std::uint32_t >(sRandom());
    machine.Write32(kParameters, std::byteswap(challenge)); // little-endian, from the GBA
    machine.Write32(kParameters + 4, static_cast< std::uint32_t >(Random(0, 6)));
    machine.Write32(kParameters + 8, static_cast< std::uint32_t >(Random(-4, 4)));
    machine.Write32(kParameters + 12, static_cast< std::uint32_t >(Random(0x200, 0x40000)));
    machine.Write32(kParameters + 16, kOutput);
    ran.merge(RunProgram(machine, "gba", code, std::array{0xabba0000u, kParameters}));
    if (machine.Read32(kOutput) != (challenge ^ kKeyMask)) {
      Report(
          std::format("gba gives the key {:08x} for {:08x}", machine.Read32(kOutput), challenge));
    }
  }

  CheckCoverage("gba", code, ran);
}

} // namespace

int main(int argc, char** argv) {
  CLI::App app("Compares gc-dspassembler with Dolphin's DSP interpreter");
  int rounds = 64;
  unsigned seed = 1;
  std::string rom;
  std::string coefficients;
  std::string card;
  std::string gba;
  app.add_option("-n,--rounds", rounds, "How often to run every instruction")
      ->capture_default_str();
  app.add_option("-s,--seed", seed, "Seed of the random numbers")->capture_default_str();
  app.add_option("--rom", rom, "The DSP's ROM, or a replacement")->check(CLI::ExistingFile);
  app.add_option("--coef", coefficients, "The DSP's coefficients")->check(CLI::ExistingFile);
  auto* cardOption = app.add_option("--card", card, "The SDK's memory card program");
  auto* gbaOption = app.add_option("--gba", gba, "The SDK's Game Boy Advance program");
  cardOption->check(CLI::ExistingFile)->needs("--rom");
  gbaOption->check(CLI::ExistingFile)->needs("--rom");
  CLI11_PARSE(app, argc, argv);
  sRandom.seed(seed);

  CDspMachine machine(rom.empty() ? Words{} : ReadWords(rom),
                      coefficients.empty() ? Words{} : ReadWords(coefficients));
  CheckDecoder();
  CheckInstructions(machine, rounds);
  for (int i = 0; i < rounds * 100; ++i) {
    CheckRandomProgram(machine);
  }

  if (!card.empty()) {
    CheckCard(machine, ReadWords(card), rounds);
  }

  if (!gba.empty()) {
    CheckGba(machine, ReadWords(gba), rounds);
  }

  std::println("{} ({} failures)", sFailures ? "failed" : "passed", sFailures);
  return sFailures ? 1 : 0;
}

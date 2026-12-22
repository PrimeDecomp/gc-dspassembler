// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/Disassembler.hpp"
#include "Files.hpp"
#include "Tools.hpp"

#include <memory>

namespace dsp::tools {
namespace {

struct SOptions {
  std::string mInput;
  std::string mOutput;
  SDisassemblyOptions mDisassembly;
};

} // namespace

void SetUpDisassembler(CLI::App& app) {
  const auto options = std::make_shared< SOptions >();
  app.add_option("input", options->mInput, "Program, as big-endian words")
      ->required()
      ->check(CLI::ExistingFile);
  app.add_option("-o,--output", options->mOutput, "Assembly source to write [standard output]");
  app.add_flag("-x,--hex", options->mDisassembly.mShowHex,
               "Show the address and words of every line in a comment");
  app.add_flag("--labels,!--no-labels", options->mDisassembly.mUseLabels,
               "Use labels for addresses [on]");
  app.add_option("-e,--entry", options->mDisassembly.mEntries,
                 "Another address where code starts; can be repeated");
  app.callback([options] {
    WriteText(options->mOutput, Disassemble(ReadProgram(options->mInput), options->mDisassembly));
  });
}

} // namespace dsp::tools

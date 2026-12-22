// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/Assembler.hpp"
#include "Files.hpp"
#include "Tools.hpp"

#include <cstdio>
#include <memory>
#include <print>

namespace dsp::tools {
namespace {

struct SOptions {
  std::string mInput;
  std::string mOutput;
};

void Run(const SOptions& options) {
  const SAssembly assembly = AssembleFile(options.mInput);
  for (const SDiagnostic& diagnostic : assembly.mDiagnostics) {
    std::print(stderr, "{}", Format(diagnostic));
  }

  if (!assembly.mOk) {
    throw CLI::RuntimeError(1);
  }

  WriteProgram(options.mOutput, assembly.mCode);
}

} // namespace

void SetUpAssembler(CLI::App& app) {
  const auto options = std::make_shared< SOptions >();
  app.add_option("input", options->mInput, "Assembly source")->required()->check(CLI::ExistingFile);
  app.add_option("-o,--output", options->mOutput, "Program to write, as big-endian words")
      ->required();
  app.callback([options] { Run(*options); });
}

} // namespace dsp::tools

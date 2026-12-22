# SPDX-License-Identifier: GPL-2.0-or-later
add_library(DolphinDsp STATIC
  Core/DSP/DSPAccelerator.cpp
  Core/DSP/DSPAnalyzer.cpp
  Core/DSP/DSPCore.cpp
  Core/DSP/DSPHWInterface.cpp
  Core/DSP/DSPMemoryMap.cpp
  Core/DSP/DSPStacks.cpp
  Core/DSP/DSPTables.cpp
  Core/DSP/Interpreter/DSPIntArithmetic.cpp
  Core/DSP/Interpreter/DSPIntBranch.cpp
  Core/DSP/Interpreter/DSPInterpreter.cpp
  Core/DSP/Interpreter/DSPIntExtOps.cpp
  Core/DSP/Interpreter/DSPIntLoadStore.cpp
  Core/DSP/Interpreter/DSPIntMisc.cpp
  Core/DSP/Interpreter/DSPIntMultiplier.cpp
  Core/DSP/Interpreter/DSPIntTables.cpp
)
target_include_directories(DolphinDsp SYSTEM PUBLIC .)

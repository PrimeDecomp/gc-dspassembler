# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.25)
project(gc-dspassembler VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
include(GNUInstallDirs)

function(set_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endfunction()

# The library: the instruction set, assembler and disassembler.
add_library(DspAssembler STATIC
  src/DspAssembler/Assembler.cpp
  src/DspAssembler/CDiagnostics.cpp
  src/DspAssembler/CLexer.cpp
  src/DspAssembler/CodeFlow.cpp
  src/DspAssembler/CParser.cpp
  src/DspAssembler/Disassembler.cpp
  src/DspAssembler/InstructionSet.cpp
)
target_include_directories(DspAssembler PUBLIC include)
set_warnings(DspAssembler)

if(NOT PROJECT_IS_TOP_LEVEL)
  return()
endif()

FetchContent_Declare(CLI11
  URL https://github.com/CLIUtils/CLI11/archive/refs/tags/v2.5.0.tar.gz
  URL_HASH SHA256=17e02b4cddc2fa348e5dbdbb582c59a3486fa2b2433e70a0c3bacb871334fd55
  FIND_PACKAGE_ARGS 2.4
)
FetchContent_MakeAvailable(CLI11)

# One program holds every tool and picks one by its own file name.
add_executable(gc-dspassembler
  src/Driver.cpp
  src/Tools/AssemblerTool.cpp
  src/Tools/DisassemblerTool.cpp
  src/Tools/Files.cpp
)
target_compile_definitions(gc-dspassembler PRIVATE GC_DSPASSEMBLER_VERSION="${PROJECT_VERSION}")
target_link_libraries(gc-dspassembler PRIVATE DspAssembler CLI11::CLI11)
set_warnings(gc-dspassembler)

install(TARGETS gc-dspassembler)
set(suffix ${CMAKE_EXECUTABLE_SUFFIX})
foreach(tool gc-dspas gc-dspdis)
  add_custom_command(TARGET gc-dspassembler POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E create_hardlink $<TARGET_FILE_NAME:gc-dspassembler> ${tool}${suffix}
            || ${CMAKE_COMMAND} -E copy $<TARGET_FILE_NAME:gc-dspassembler> ${tool}${suffix}
    WORKING_DIRECTORY $<TARGET_FILE_DIR:gc-dspassembler>
    VERBATIM
  )
  install(PROGRAMS $<TARGET_FILE_DIR:gc-dspassembler>/${tool}${suffix}
    DESTINATION ${CMAKE_INSTALL_BINDIR})
endforeach()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(extern/dolphin-dsp)
  add_subdirectory(tests)
endif()

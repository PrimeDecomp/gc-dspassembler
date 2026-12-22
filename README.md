# gc-dspassembler

An assembler and disassembler for the audio DSP of the GameCube and Wii.

- The disassembler follows the program's code, so jump tables come out as data with labels, not as
  meaningless instructions.
- Its output assembles to exactly the same program. Words that assembly cannot express exactly are
  written as `cw`.
- The assembler takes the same source as Dolphin's DSPTool, and points at the exact spot of an error.

## Building

Needs CMake 3.25 and a C++23 compiler. [CLI11](https://github.com/CLIUtils/CLI11) is downloaded if it
is not installed.

```sh
cmake -B build
cmake --build build
ctest --test-dir build
```

## Using

`gc-dspassembler` holds all the tools. It runs the one that its file name asks for, or the one named
by its first argument, so these are the same:

```sh
gc-dspas ucode.ds -o ucode.bin
gc-dspassembler as ucode.ds -o ucode.bin
```

| Program     | Subcommand | Does                   |
| ----------- | ---------- | ---------------------- |
| `gc-dspas`  | `as`       | Assembles a program    |
| `gc-dspdis` | `dis`      | Disassembles a program |

Programs are raw big-endian words. `gc-dspdis -x` adds the address and words of every line. If a
program has code that nothing in it refers to, `-e ADDRESS` tells the disassembler where it starts.

The `DspAssembler` library can be used from CMake with `add_subdirectory`.

## Differences from DSPTool

- `clrl` can clear either accumulator; DSPTool always writes `$AC1.L`.
- Operators have their usual precedence, and `a-b-c` is `(a-b)-c`.
- A register that the instruction cannot encode is an error, not a different register.
- `cw` takes a list of values.

## Credits

This program exists because of the people who worked out how the DSP works:

- Duddie and Tratax, who reverse engineered the DSP and documented its instruction set.
- Hermes and wntrmute, who worked on the original gcdsptool assembler.
- The [Dolphin Emulator Project](https://dolphin-emu.org), whose DSPTool, DSP documentation and
  emulation of the DSP are the reference for the instruction set and assembly syntax used here.

## License

GPL-2.0-or-later, the same as Dolphin. See [LICENSE](LICENSE).

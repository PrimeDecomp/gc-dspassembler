// SPDX-License-Identifier: GPL-2.0-or-later

#include "Files.hpp"

#include <CLI/Error.hpp>

#include <cstdio>
#include <format>
#include <fstream>
#include <iterator>
#include <print>

namespace dsp::tools {
namespace {

constexpr std::size_t kMaxWords = 0x10000;

void WriteFile(const std::string& path, std::string_view contents) {
  std::ofstream out(path, std::ios::binary);
  out.write(contents.data(), static_cast< std::streamsize >(contents.size()));
  out.close();
  if (!out) {
    Fail(std::format("cannot write '{}'", path));
  }
}

} // namespace

void Fail(std::string_view message) {
  std::println(stderr, "error: {}", message);
  throw CLI::RuntimeError(1);
}

std::vector< u16 > ReadProgram(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  const std::string bytes(std::istreambuf_iterator< char >(in), {});
  if (!in) {
    Fail(std::format("cannot read '{}'", path));
  }

  if (bytes.empty() || bytes.size() % 2 != 0 || bytes.size() / 2 > kMaxWords) {
    Fail(std::format("'{}' is not a DSP program: it has {} bytes", path, bytes.size()));
  }

  std::vector< u16 > code(bytes.size() / 2);
  for (std::size_t i = 0; i < code.size(); ++i) {
    const auto high = static_cast< u8 >(bytes[i * 2]);
    const auto low = static_cast< u8 >(bytes[i * 2 + 1]);
    code[i] = static_cast< u16 >(high << 8 | low);
  }

  return code;
}

void WriteProgram(const std::string& path, std::span< const u16 > code) {
  std::string bytes;
  bytes.reserve(code.size() * 2);
  for (const u16 word : code) {
    bytes += static_cast< char >(word >> 8);
    bytes += static_cast< char >(word & 0xff);
  }

  WriteFile(path, bytes);
}

void WriteText(const std::string& path, std::string_view text) {
  if (path.empty()) {
    std::print("{}", text);
  } else {
    WriteFile(path, text);
  }
}

} // namespace dsp::tools

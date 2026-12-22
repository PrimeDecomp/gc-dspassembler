// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// Reduced from Dolphin's header of the same name to what the DSP interpreter needs.

#pragma once

#include <cstddef>
#include <type_traits>

// An unsigned bit field of a union with its raw value.
template <std::size_t position, std::size_t bits, typename T>
struct BitField
{
  using StorageType =
      typename std::conditional_t<std::is_enum_v<T>, std::underlying_type<T>,
                                  std::type_identity<T>>::type;
  static_assert(std::is_unsigned_v<StorageType>);

  constexpr T Value() const
  {
    return static_cast<T>((storage >> position) & ((1u << bits) - 1));
  }
  constexpr operator T() const { return Value(); }

  StorageType storage;
};

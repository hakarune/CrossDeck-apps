#pragma once

// GPL-3.0-or-later.
#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

template <typename T, typename... Args>
std::enable_if_t<!std::is_array_v<T>, std::unique_ptr<T>> makeUniqueNoThrow(Args&&... args) {
  return std::unique_ptr<T>(new (std::nothrow) T(std::forward<Args>(args)...));
}

template <typename T>
std::enable_if_t<std::is_array_v<T>, std::unique_ptr<T>> makeUniqueNoThrow(size_t count) {
  return std::unique_ptr<T>(new (std::nothrow) std::remove_extent_t<T>[count]());
}

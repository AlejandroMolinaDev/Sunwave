#pragma once

#include <functional>

namespace sunwave
{

/** Intentional exact float comparison (bit-exact fast paths, settled smoothers). */
template <typename T>
[[nodiscard]] constexpr bool exactlyEqual (T a, T b) noexcept
{
    return std::equal_to<T>() (a, b);
}

} // namespace sunwave

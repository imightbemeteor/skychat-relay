#pragma once

#include <string_view>

namespace SkyChat
{
  // The plugin version, "major.minor.patch", from the CMake project version.
  std::string_view VersionString() noexcept;
}

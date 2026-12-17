#pragma once

#include "LayoutType.hpp"

#include <string>

namespace util
{
std::string
layout_to_string(LayoutType layout);

std::optional<LayoutType>
layout_from_string(std::string_view name);

} // namespace util

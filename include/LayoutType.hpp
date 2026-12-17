#pragma once

#include <optional>
#include <string_view>

enum class LayoutType
{
    Floating = 0,
    MasterStack,
    Monocle,
    Dwindle,
    COUNT, // Not a real layout
};


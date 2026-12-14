#pragma once

#include <optional>
#include <string_view>

enum class LayoutType
{
    Floating = 0,
    MasterStack,
    Manual,
    Monocle,
    COUNT, // Not a real layout
};

// nullopt for an unknown name. "master-stack" is accepted as well, since
// layout.set has always used that spelling
inline std::optional<LayoutType>
layout_from_string(std::string_view name)
{
    if (name == "floating")
        return LayoutType::Floating;
    if (name == "master_stack" || name == "master-stack")
        return LayoutType::MasterStack;
    if (name == "monocle")
        return LayoutType::Monocle;
    return std::nullopt;
}

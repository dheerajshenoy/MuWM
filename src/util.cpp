#include "util.hpp"

namespace util
{
std::string
layout_to_string(LayoutType layout)
{
    switch (layout)
    {
        case LayoutType::Floating:
            return "floating";
        case LayoutType::Monocle:
            return "monocle";
        default:
            return "master_stack";
    }
}

std::optional<LayoutType>
layout_from_string(std::string_view name)
{
    if (name == "floating")
        return LayoutType::Floating;
    if (name == "master_stack" || name == "master-stack")
        return LayoutType::MasterStack;
    if (name == "monocle")
        return LayoutType::Monocle;
    if (name == "dwindle")
        return LayoutType::Dwindle;
    return std::nullopt;
}

} // namespace util

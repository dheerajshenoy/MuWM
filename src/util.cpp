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
} // namespace util

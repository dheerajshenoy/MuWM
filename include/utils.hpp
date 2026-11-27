#pragma once

#include "wlroots.hpp"

#include <optional>
#include <string>

struct utils
{
    static std::optional<wlr_direction>
    directionFromString(const std::string &dir)
    {
        if (dir == "left")
            return WLR_DIRECTION_LEFT;
        if (dir == "right")
            return WLR_DIRECTION_RIGHT;
        if (dir == "up")
            return WLR_DIRECTION_UP;
        if (dir == "down")
            return WLR_DIRECTION_DOWN;
        return std::nullopt;
    }
};

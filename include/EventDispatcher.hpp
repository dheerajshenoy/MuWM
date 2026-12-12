#pragma once

#include "EventType.hpp"

// clang-format off
#include "lua.hpp"
#include "LuaBridge/LuaBridge.h"
// clang-format on

#include <unordered_map>
#include <vector>

struct EventListener
{
    uint64_t id; // unique per registration
    luabridge::LuaRef fn;
    bool once;
};

class EventDispatcher
{
public:
    void dispatch(EventType event);
    void add(EventType event, luabridge::LuaRef fn, bool once = false);
    void remove(EventType event, const luabridge::LuaRef &fn);
    void clear();

private:
    std::unordered_map<EventType, std::vector<EventListener>> m_listeners;
    uint64_t m_next_id = 0;
};

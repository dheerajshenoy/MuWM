#include "EventDispatcher.hpp"

#include "wlroots.hpp"

#include <algorithm>

void
EventDispatcher::dispatch(EventType event)
{
    auto it = m_listeners.find(event);
    if (it == m_listeners.end())
        return;

    const std::vector<EventListener> snapshot
        = it->second; // callbacks may mutate the real one
    std::vector<uint64_t> fired_once;

    for (const auto &l : snapshot)
    {
        if (auto result = l.fn(); !result)
            wlr_log(WLR_ERROR, "Event callback failed: %s",
                    result.message().c_str());

        if (l.once)
            fired_once.push_back(l.id);
    }

    // Look the event up again: a callback may have added the first listener
    // of another event and rehashed the map, invalidating `it`
    auto &vec = m_listeners[event];
    std::erase_if(vec, [&](const EventListener &l)
    { return std::ranges::find(fired_once, l.id) != fired_once.end(); });
}

void
EventDispatcher::add(EventType event, luabridge::LuaRef fn, bool once)
{
    m_listeners[event].push_back({m_next_id++, std::move(fn), once});
}

void
EventDispatcher::remove(EventType event, const luabridge::LuaRef &fn)
{
    auto it = m_listeners.find(event);
    if (it == m_listeners.end())
        return;
    std::erase_if(it->second,
                  [&](const EventListener &l) { return l.fn == fn; });
}

void
EventDispatcher::clear()
{
    m_listeners.clear();
}

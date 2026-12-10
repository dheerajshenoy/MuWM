#include "EventDispatcher.hpp"

#include <algorithm>

void
EventDispatcher::dispatch(EventType event)
{
    auto it = listeners.find(event);
    if (it != listeners.end())
    {
        for (const auto &listener : it->second)
        {
            listener(event);
        }
    }
}

void
EventDispatcher::add(EventType event, std::function<void(EventType)> listener,
                     bool once)
{
    listeners[event].push_back(listener);
    if (once)
    {
        auto wrapper = [this, event, listener](EventType e)
        {
            listener(e);
            remove(event, listener);
        };
        listeners[event].back() = wrapper;
    }
}

void
EventDispatcher::remove(EventType event,
                        std::function<void(EventType)> listener)
{
    auto it = listeners.find(event);
    if (it != listeners.end())
    {
        auto &vec = it->second;
        vec.erase(std::remove_if(vec.begin(), vec.end(),
                                 [&](const std::function<void(EventType)> &l)
        { return l.target_type() == listener.target_type(); }),
                  vec.end());
    }
}

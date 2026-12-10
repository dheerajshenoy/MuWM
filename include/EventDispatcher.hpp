#pragma once

#include "EventType.hpp"

#include <functional>
#include <unordered_map>
#include <vector>

class EventDispatcher
{
public:
    void dispatch(EventType event);
    void add(EventType event, std::function<void(EventType)> listener,
             bool once = false);
    void remove(EventType event, std::function<void(EventType)> listener);

private:
    std::unordered_map<EventType, std::vector<std::function<void(EventType)>>>
        listeners;
};

#pragma once

#include <functional>

extern "C"
{
#include <wayland-server-core.h>
}

template <typename Owner, typename EventData = void> class Listener
{
public:
    using Callback = std::function<void(Owner *, EventData *)>;

    wl_listener listener{nullptr};
    Owner *owner{nullptr};
    Callback callback = nullptr;

    void connect(wl_signal *signal, Owner *target, Callback cb)
    {
        disconnect();
        owner           = target;
        callback        = cb;
        listener.notify = &Listener::trampoline;
        wl_signal_add(signal, &listener);
    }

    void disconnect()
    {
        if (listener.link.next)
        {
            wl_list_remove(&listener.link);
            listener.link.next = nullptr;
            listener.link.prev = nullptr;
        }

        owner    = nullptr;
        callback = nullptr;
    }

    ~Listener()
    {
        disconnect();
    }

    Listener()                            = default;
    Listener(const Listener &)            = delete;
    Listener &operator=(const Listener &) = delete;
    Listener(Listener &&)                 = delete;
    Listener &operator=(Listener &&)      = delete;

private:
    static void trampoline(struct wl_listener *listener, void *data)
    {
        Listener *self = reinterpret_cast<Listener *>(listener);
        if (self->owner && self->callback)
        {
            (self->callback)(self->owner, static_cast<EventData *>(data));
        }
    }
};

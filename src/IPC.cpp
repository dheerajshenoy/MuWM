#include "IPC.hpp"

#include "MuWM.hpp"
#include "utils.hpp"

#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{
// stop a client from flooding us
static constexpr size_t kMaxInbuf = 64 * 1024;
} // namespace

IPC::IPC(MuWM *wm, wl_event_loop *loop) : m_wm(wm), m_loop(loop)
{
    registerCommands();
}

IPC::~IPC()
{
    stop();
}

int
IPC::listenCallback(int fd, uint32_t mask, void *data)
{
    (void)mask;
    IPC *self = static_cast<IPC *>(data);

    int cfd = accept4(fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (cfd < 0)
    {
        if (errno != EAGAIN && errno != EWOULDBLOCK)
            wlr_log_errno(WLR_ERROR, "ipc: accept");
        return 0;
    }

    auto client    = std::make_unique<IPC::Client>();
    client->ipc    = self;
    client->fd     = cfd;
    client->source = wl_event_loop_add_fd(self->m_loop, cfd, WL_EVENT_READABLE,
                                          clientCallback, client.get());
    self->m_clients.emplace(cfd, std::move(client));

    wlr_log(WLR_INFO, "ipc: client connected (fd=%d)", cfd);

    return 0;
}

int
IPC::clientCallback(int fd, uint32_t mask, void *data)
{
    (void)mask;
    Client *c = static_cast<Client *>(data);
    IPC *self = c->ipc;
    bool eof  = false;

    // Read everything the client has sent us, and append it to the input
    // buffer.
    char buf[4096];
    for (;;)
    {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n > 0)
        {
            c->inbuf.append(buf, n);
            if (c->inbuf.size() > kMaxInbuf)
            {
                wlr_log(WLR_ERROR, "ipc: client input buffer overflow");
                self->removeClient(c);
                return 0; // c is gone
            }

            continue;
        }

        if (n == 0)
        {
            eof = true;
            break;
        }

        if (errno == EINTR)
            continue;

        if (errno == EAGAIN || errno == EWOULDBLOCK)
        {
            break;
        }

        wlr_log_errno(WLR_ERROR, "ipc: read");
        self->removeClient(c);
        return 0;
    }

    // Handle every complete line in the buffer.
    size_t pos;
    while ((pos = c->inbuf.find('\n')) != std::string::npos)
    {
        std::string line = c->inbuf.substr(0, pos);
        c->inbuf.erase(0, pos + 1);

        if (!line.empty() && line.back() == '\r')
            line.pop_back();

        if (!line.empty())
            self->handleLine(*c, line);
    }

    if (eof)
        self->removeClient(c);

    return 0;
}

bool
IPC::start(const std::string &display)
{
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (!runtime)
    {
        wlr_log(WLR_ERROR, "XDG_RUNTIME_DIR not set");
        return false;
    }
    return startAt(std::string(runtime) + "/muwm-" + display + ".sock");
}

bool
IPC::startAt(const std::string &path)
{
    m_path = path;

    m_listen_fd
        = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (m_listen_fd < 0)
    {
        wlr_log_errno(WLR_ERROR, "Failed to create IPC socket");
        return false;
    }

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;

    if (m_path.size() >= sizeof(addr.sun_path))
    {
        wlr_log(WLR_ERROR, "ipc: socket path too long");
        return false;
    }

    std::strncpy(addr.sun_path, m_path.c_str(), sizeof(addr.sun_path) - 1);

    unlink(m_path.c_str()); // remove a stale socket left by a crashed run

    if (bind(m_listen_fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0
        || listen(m_listen_fd, 8) < 0)
    {
        wlr_log_errno(WLR_ERROR, "ipc: bind/listen");
        return false;
    }

    // The key line: wake us when someone connects.
    m_listen_source = wl_event_loop_add_fd(
        m_loop, m_listen_fd, WL_EVENT_READABLE, listenCallback, this);

    setenv("MUWM_SOCK", m_path.c_str(),
           1); // child processes will find the socket here
    wlr_log(WLR_INFO, "ipc: listening on %s", m_path.c_str());

    return true;
}

void
IPC::stop()
{
    for (auto &[fd, c] : m_clients)
    {
        wl_event_source_remove(c->source);
        close(fd);
    }
    m_clients.clear();

    if (m_listen_source)
    {
        wl_event_source_remove(m_listen_source);
        m_listen_source = nullptr;
    }

    if (m_listen_fd >= 0)
    {
        close(m_listen_fd);
        m_listen_fd = -1;
    }

    if (!m_path.empty())
    {
        unlink(m_path.c_str());
        m_path.clear();
    }
}

void
IPC::removeClient(Client *c)
{
    int fd = c->fd;
    wl_event_source_remove(c->source);
    close(fd);
    m_clients.erase(fd);
    wlr_log(WLR_INFO, "ipc: client disconnected (fd=%d)", fd);
}

void
IPC::handleLine(Client &c, const std::string &line)
{

    using nlohmann::json;
    IPCReply reply;

    json req = json::parse(line, nullptr, false);

    if (req.is_discarded() || !req.is_object())
    {
        reply = {false, nullptr, "invalid JSON"};
    }
    else if (!req.contains("command") || !req["command"].is_string())
    {
        reply = {false, nullptr, "missing command"};
    }
    else
    {
        std::string command = req["command"];
        json args           = req.value("args", json::object());

        auto it = m_commands.find(command);
        if (it == m_commands.end())
        {
            reply = {false, nullptr, "unknown command: " + command};
        }
        else
        {
            try
            {
                reply = it->second(args);
            }
            catch (const json::exception &e)
            {
                reply = {false, nullptr,
                         std::string("bad arguments: ") + e.what()};
            }
        }
    }

    json out = reply.ok ? json{{"ok", true}, {"data", reply.data}}
                        : json{{"ok", false}, {"error", reply.error}};

    wlr_log(WLR_INFO, "ipc: client %d -> %s", c.fd, out.dump().c_str());
    const std::string msg = out.dump() + '\n';
    wlr_log(WLR_DEBUG, "ipc: client %d -> %s", c.fd, msg.c_str());

    // MSG_NOSIGNAL: a client that hung up must not SIGPIPE the compositor.
    size_t off = 0;
    while (off < msg.size())
    {
        ssize_t n
            = send(c.fd, msg.data() + off, msg.size() - off, MSG_NOSIGNAL);
        if (n > 0)
        {
            off += size_t(n);
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        // EAGAIN (socket full) or EPIPE: small replies never hit the first;
        // drop the rest rather than block the compositor.
        wlr_log_errno(WLR_ERROR, "ipc: send");
        break;
    }
}

// This is where the IPC commands are registered. Each command has a name, a
// description, and a handler that takes the command's arguments and returns
// a reply.
void
IPC::registerCommands()
{
    using namespace nlohmann;
    registerCommand("ping",
                    [](const json &) { return IPCReply{true, "pong", ""}; });

    registerCommand("quit", [this](const json &)
    {
        m_wm->quit();
        return IPCReply{true, nullptr, ""};
    });

    registerCommand("version", [](const json &)
    { return IPCReply{true, std::string(PROJECT_VERSION), ""}; });

    // window commands

    registerCommand("window.focus", [this](const json &args)
    {
        if (!args.is_object() || !args.contains("direction")
            || !args["direction"].is_string())
        {
            return IPCReply{false, nullptr, "missing direction"};
        }

        const std::string dir = args["direction"];
        auto d                = utils::directionFromString(dir);
        if (!d)
            return IPCReply{false, nullptr, "invalid direction: " + dir};

        m_wm->focus(*d);
        return IPCReply{true, nullptr, ""};
    });

    registerCommand("window.close", [this](const json &)
    {
        m_wm->close();
        return IPCReply{true, nullptr, ""};
    });

    registerCommand("window.fullscreen", [this](const json &)
    {
        m_wm->toggleFullscreen();
        return IPCReply{true, nullptr, ""};
    });

    registerCommand("window.floating", [this](const json &)
    {
        m_wm->toggleFloating();
        return IPCReply{true, nullptr, ""};
    });

    registerCommand("windows", [this](const json &)
    {
        json out = json::array();
        for (const auto &w : m_wm->allToplevels())
        {
            out.push_back({
                {"id", w->id},
                {"floating", w->floating},
                {"fullscreen", w->fullscreen},
                {"sticky", w->sticky},
                {"focused", w == m_wm->focusedToplevel()},
                {"title", w->title()},
                {"appId", w->appId()},
                {"dialog", w->isDialog()},
                {"modal", w->isModal()},
                {"hasModalChild", w->hasModalChild()},
                {"fixedSize", w->isFixedSize()},
                {"xwayland", w->xsurface != nullptr},
                {"geometry",
                 {{"x", w->slot.x},
                  {"y", w->slot.y},
                  {"width", w->slot.width},
                  {"height", w->slot.height}}},
                {"workspace", w->workspace ? w->workspace->name : ""},
                {"sizeLimits",
                 {{"minWidth", w->limits.minW},
                  {"minHeight", w->limits.minH},
                  {"maxWidth", w->limits.maxW},
                  {"maxHeight", w->limits.maxH}}},
                {"output", m_wm->focusedOutput()
                               ? m_wm->focusedOutput()->output->name
                               : ""},
            });
        }
        return IPCReply{true, out, ""};
    });

    registerCommand("outputs", [this](const json &)
    {
        json out = json::array();
        for (const auto &output : m_wm->outputs())
        {
            wlr_output *wlo = output->output;
            const struct wlr_output_layout_output *layoutOutput
                = wlr_output_layout_get(m_wm->outputLayout(), wlo);
            out.push_back({
                {"name", wlo->name},
                {"focused", output == m_wm->focusedOutput()},
                {"geometry",
                 {{"x", layoutOutput->x},
                  {"y", layoutOutput->y},
                  {"width", wlo->phys_width},
                  {"height", wlo->phys_height}}},
                {"mode",
                 {{"width", wlo->current_mode->width},
                  {"height", wlo->current_mode->height},
                  {"refresh", wlo->current_mode->refresh}}},
                {"scale", wlo->scale},
                {"enabled", wlo->enabled},
                {"make", wlo->make},
                {"model", wlo->model},
            });
        }
        return IPCReply{true, out, ""};
    });

    registerCommand("workspaces", [this](const json &)
    {
        json out = json::array();
        for (const auto &ws : m_wm->focusedOutput()->workspaces)
        {
            out.push_back({
                {"id", ws->id},
                {"name", ws->name},
                {"focused", ws == m_wm->currentWorkspace()},
                {"output", ws->output ? ws->output->output->name : ""},
                {"master_ratio", ws->masterRatio >= 0.0f
                                     ? ws->masterRatio
                                     : m_wm->config().layout.master_ratio},
            });
        }
        return IPCReply{true, out, ""};
    });
}

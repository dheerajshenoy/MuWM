#pragma once

#include "nlohmann/json.hpp"

#include <memory>
#include <string>
#include <unordered_map>

struct wl_event_loop;
struct wl_event_source;

class MuWM;

struct IPCReply
{
    bool ok;
    nlohmann::json data;
    std::string error;
};

using IPCHandler = std::function<IPCReply(const nlohmann::json &args)>;

class IPC
{
public:
    IPC(MuWM *wm, wl_event_loop *loop);
    ~IPC();

    // $XDG_RUNTIME_DIR/muwm-<display>.sock
    bool start(const std::string &display);
    // An explicit socket path, from mu.config.ipc.socket.
    bool startAt(const std::string &path);
    void stop();

    const std::string &socketPath() const
    {
        return m_path;
    }

    void registerCommand(const std::string &command, IPCHandler handler)
    {
        m_commands[command] = std::move(handler);
    }

private:
    static int listenCallback(int fd, uint32_t mask, void *data);
    static int clientCallback(int fd, uint32_t mask, void *data);

    struct Client
    {
        IPC *ipc = nullptr;
        int fd;
        wl_event_source *source = nullptr;
        std::string inbuf;
    };

    void removeClient(Client *c);
    void handleLine(Client &c, const std::string &line);

    void registerCommands();

private:
    MuWM *m_wm = nullptr;
    std::string m_path;
    wl_event_loop *m_loop            = nullptr;
    wl_event_source *m_listen_source = nullptr;
    int m_listen_fd                  = -1;

    std::unordered_map<int, std::unique_ptr<Client>> m_clients;
    std::unordered_map<std::string, IPCHandler> m_commands;
};

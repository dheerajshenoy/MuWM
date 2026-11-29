#include "argparse.hpp"
#include "nlohmann/json.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <list>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{

std::string
socketPath()
{
    if (const char *s = getenv("MUWM_SOCK"))
        return s;

    const char *runtime = getenv("XDG_RUNTIME_DIR");
    const char *display = getenv("WAYLAND_DISPLAY");
    if (!runtime || !display)
        return {};
    return std::string(runtime) + "/muwm-" + display + ".sock";
}

int
connectTo(const std::string &path)
{
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path))
    {
        fprintf(stderr, "muwmctl: socket path too long\n");
        return -1;
    }
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;
    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        fprintf(stderr, "muwmctl: connect %s: %s\n", path.c_str(),
                strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

bool
sendAll(int fd, const std::string &msg)
{
    size_t off = 0;
    while (off < msg.size())
    {
        ssize_t n = send(fd, msg.data() + off, msg.size() - off, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        off += size_t(n);
    }
    return true;
}

// One reply is one line.
bool
readLine(int fd, std::string &out)
{
    char buf[4096];
    for (;;)
    {
        if (auto nl = out.find('\n'); nl != std::string::npos)
        {
            out.resize(nl);
            return true;
        }
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false; // server closed before a full line
        out.append(buf, size_t(n));
    }
}

// One IPC command: its subcommand parser, and how its flags become the
// request's "args". Kept in a std::list because add_subparser stores
// references, so the parsers must never move.
struct Command
{
    using ArgsFn = std::function<nlohmann::json(argparse::ArgumentParser &)>;

    Command(const char *name, const char *description, ArgsFn makeArgs = {},
            argparse::ArgumentParser *group = nullptr)
        : name(name), parser(cliWord(name)), makeArgs(std::move(makeArgs)),
          group(group)
    {
        parser.add_description(description);
    }

    static std::string cliWord(const std::string &n)
    {
        const auto dot = n.rfind('.');
        return dot == std::string::npos ? n : n.substr(dot + 1);
    }

    std::string name;
    argparse::ArgumentParser parser;
    ArgsFn makeArgs;                           // empty: no args
    argparse::ArgumentParser *group = nullptr; // nullptr: top-level command
};

} // namespace

int
main(int argc, char **argv)
{
    using nlohmann::json;

    argparse::ArgumentParser parser("muwmctl", "0.1.0");
    parser.add_description("Command-line client for the MUWM IPC socket");
    parser.add_argument("-s", "--socket")
        .help("Path to the IPC socket (default: $MUWM_SOCK or "
              "$XDG_RUNTIME_DIR/muwm-$WAYLAND_DISPLAY.sock)");

    std::list<Command> commands;
    std::list<argparse::ArgumentParser> groups; // stable, like commands

    auto &window = groups.emplace_back("window");
    window.add_description("Act on windows");

    commands.emplace_back("ping", "Ping the compositor, expect a pong reply");
    commands.emplace_back("version", "Get the compositor version");
    commands.emplace_back("quit", "Ask the compositor to exit");
    commands.emplace_back("windows", "List all windows and their properties");
    commands.emplace_back("outputs", "List all outputs and their properties");
    commands.emplace_back("workspaces", "List all workspaces and their properties");

    auto &focus = commands.emplace_back("window.focus",
                                        "Focus the window in a direction",
                                        [](argparse::ArgumentParser &p)
    { return json{{"direction", p.get<std::string>("direction")}}; }, &window);
    focus.parser.add_argument("direction")
        .help("left, right, up, down")
        .choices("left", "right", "up", "down");

    commands.emplace_back("window.close", "Close the focused window");
    commands.emplace_back("window.fullscreen",
                          "Toggle fullscreen on the focused window");
    commands.emplace_back("window.floating",
                          "Toggle floating on the focused window");

    for (Command &cmd : commands)
        (cmd.group ? *cmd.group : parser).add_subparser(cmd.parser);

    for (auto &g : groups)
        parser.add_subparser(g);

    if (argc < 2)
    {
        std::cerr << parser << std::endl;
        return 2;
    }

    try
    {
        parser.parse_args(argc, argv);
    }
    catch (const std::runtime_error &e)
    {
        fprintf(stderr, "muwmctl: %s\n", e.what());
        return 2;
    }

    Command *used = nullptr;
    for (Command &cmd : commands)
    {
        const bool hit = cmd.group
                             ? parser.is_subcommand_used(*cmd.group)
                                   && cmd.group->is_subcommand_used(cmd.parser)
                             : parser.is_subcommand_used(cmd.parser);
        if (hit)
        {
            used = &cmd;
            break;
        }
    }

    if (!used)
    {
        fprintf(stderr, "muwmctl: no command specified\n");
        return 2;
    }

    const json req = {
        {"command", used->name},
        {"args",
         used->makeArgs ? used->makeArgs(used->parser) : json::object()},
    };

    const std::string path
        = parser.present<std::string>("--socket").value_or(socketPath());

    if (path.empty())
    {
        fprintf(stderr, "muwmctl: no MUWM_SOCK, and XDG_RUNTIME_DIR or "
                        "WAYLAND_DISPLAY is unset\n");
        return 1;
    }

    int fd = connectTo(path);
    if (fd < 0)
        return 1;

    std::string line;
    if (!sendAll(fd, req.dump() + '\n') || !readLine(fd, line))
    {
        fprintf(stderr, "muwmctl: no reply from muwm\n");
        close(fd);
        return 1;
    }
    close(fd);

    const json reply = json::parse(line, nullptr, false);
    if (reply.is_discarded() || !reply.is_object())
    {
        fprintf(stderr, "muwmctl: bad reply: %s\n", line.c_str());
        return 1;
    }

    if (!reply.value("ok", false))
    {
        fprintf(stderr, "muwmctl: %s\n",
                reply.value("error", std::string("error")).c_str());
        return 1;
    }

    // Strings print bare (pong), everything else as JSON.
    const json &data = reply["data"];
    if (data.is_string())
        printf("%s\n", data.get<std::string>().c_str());
    else if (!data.is_null())
        printf("%s\n", data.dump(2).c_str());
    return 0;
}

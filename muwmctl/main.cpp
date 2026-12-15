#include "argparse.hpp"
#include "nlohmann/json.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{
int sock_fd{-1};
struct sockaddr_un addr;

bool
init_socket()
{
    sock_fd                = socket(AF_UNIX, SOCK_STREAM, 0);
    addr.sun_family        = AF_UNIX;
    const char *socketpath = getenv("MUWM_SOCKET");
    if (!socketpath)
    {
        close(sock_fd);
        return false;
    }

    std::strcpy(addr.sun_path, socketpath);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)))
    {
        std::cerr << "Failed to connect to MuWM IPC socket at " << socketpath
                  << std::endl;
        close(sock_fd);
        return false;
    }

    return true;
}

void
send_message(const nlohmann::json &msg)
{
    std::string str = msg.dump();
    str += "\n";
    send(sock_fd, str.c_str(), str.size(), 0);
}

bool
receive_message()
{
    char buf[1024];
    std::string reply;

    while (!reply.contains("\n"))
    {
        ssize_t n = recv(sock_fd, buf, sizeof(buf) - 1, 0);
        if (n <= 0)
            return false;
        reply.append(buf, n);
    }

    // pretty print the JSON reply
    try
    {
        auto j = nlohmann::json::parse(reply);
        if (!j.value("ok", false))
        {
            std::cerr << "Error: " << j.value("error", "unknown error")
                      << std::endl;
            return false;
        }
        // Actions reply with just {"ok": true}, which is not worth printing
        if (j.size() > 1)
            std::cout << j.dump(2) << std::endl;
    }
    catch (const nlohmann::json::exception &e)
    {
        std::cerr << "Failed to parse JSON reply: " << e.what() << std::endl;
        return false;
    }

    return true;
}

} // namespace

int
main(int argc, char **argv)
{
    argparse::ArgumentParser parser("muwmctl", MUWMCTL_VERSION);

    // Queries
    argparse::ArgumentParser windows_command("windows");
    windows_command.add_description("List windows");

    argparse::ArgumentParser outputs_command("outputs");
    outputs_command.add_description("List outputs");

    argparse::ArgumentParser workspaces_command("workspaces");
    workspaces_command.add_description("List workspaces");

    argparse::ArgumentParser activewindow_command("activewindow");
    activewindow_command.add_description("Get the active window");

    argparse::ArgumentParser cursor_command("cursor");
    cursor_command.add_description("Get cursor information");

    // window
    argparse::ArgumentParser window_command("window");
    window_command.add_description("Window operations");

    argparse::ArgumentParser window_focus_command("focus");
    window_focus_command.add_description(
        "Focus a window in a direction, or the next or previous one");
    window_focus_command.add_argument("direction")
        .choices("left", "right", "up", "down", "next", "prev")
        .help("Direction to focus");

    argparse::ArgumentParser window_move_command("move");
    window_move_command.add_description("Move a window in a direction");
    window_move_command.add_argument("direction")
        .choices("left", "right", "up", "down")
        .help("Direction to move");

    argparse::ArgumentParser window_close_command("close");
    window_close_command.add_description("Close a window");

    argparse::ArgumentParser window_maximize_command("maximize");
    window_maximize_command.add_description("Toggle maximize on a window");

    argparse::ArgumentParser window_fullscreen_command("fullscreen");
    window_fullscreen_command.add_description("Toggle fullscreen on a window");

    argparse::ArgumentParser window_fake_fullscreen_command("fake-fullscreen");
    window_fake_fullscreen_command.add_description(
        "Toggle fake fullscreen on a window");

    argparse::ArgumentParser window_sticky_command("sticky");
    window_sticky_command.add_description("Toggle sticky on a window");

    argparse::ArgumentParser window_floating_command("floating");
    window_floating_command.add_description("Toggle floating on a window");

    argparse::ArgumentParser window_swap_master_command("swap-master");
    window_swap_master_command.add_description(
        "Swap the focused window with the master window");

    argparse::ArgumentParser window_to_workspace_command("to-workspace");
    window_to_workspace_command.add_description(
        "Move a window to a workspace");
    window_to_workspace_command.add_argument("workspace")
        .scan<'i', int>()
        .help("Workspace number, starting at 1");

    for (auto *c :
         {&window_focus_command, &window_move_command, &window_close_command,
          &window_maximize_command, &window_fullscreen_command,
          &window_fake_fullscreen_command, &window_sticky_command,
          &window_floating_command, &window_swap_master_command,
          &window_to_workspace_command})
        window_command.add_subparser(*c);

    // workspace
    argparse::ArgumentParser workspace_command("workspace");
    workspace_command.add_description("Workspace operations");

    argparse::ArgumentParser workspace_show_command("show");
    workspace_show_command.add_description("Show a workspace");
    workspace_show_command.add_argument("workspace")
        .scan<'i', int>()
        .help("Workspace number, starting at 1");

    argparse::ArgumentParser workspace_next_command("next");
    workspace_next_command.add_description("Show the next workspace");

    argparse::ArgumentParser workspace_prev_command("prev");
    workspace_prev_command.add_description("Show the previous workspace");

    for (auto *c : {&workspace_show_command, &workspace_next_command,
                    &workspace_prev_command})
        workspace_command.add_subparser(*c);

    // output
    argparse::ArgumentParser output_command("output");
    output_command.add_description("Output operations");

    argparse::ArgumentParser output_focus_command("focus");
    output_focus_command.add_description(
        "Focus an output in a direction, or the next or previous one");
    output_focus_command.add_argument("direction")
        .choices("left", "right", "up", "down", "next", "prev")
        .help("Direction to focus");

    output_command.add_subparser(output_focus_command);

    // layout
    argparse::ArgumentParser layout_command("layout");
    layout_command.add_description("Layout operations");

    argparse::ArgumentParser layout_set_command("set");
    layout_set_command.add_description("Set the layout of the workspace");
    layout_set_command.add_argument("name")
        .choices("master-stack", "monocle", "floating")
        .help("Layout name");

    argparse::ArgumentParser layout_next_command("next");
    layout_next_command.add_description("Switch to the next layout");

    argparse::ArgumentParser layout_prev_command("prev");
    layout_prev_command.add_description("Switch to the previous layout");

    for (auto *c : {&layout_set_command, &layout_next_command,
                    &layout_prev_command})
        layout_command.add_subparser(*c);

    // reload, quit
    argparse::ArgumentParser reload_command("reload");
    reload_command.add_description("Reload the configuration");

    argparse::ArgumentParser quit_command("quit");
    quit_command.add_description("Quit the compositor");

    for (auto *c : {&windows_command, &window_command, &outputs_command,
                    &output_command, &workspaces_command, &workspace_command,
                    &layout_command, &activewindow_command,
                    &reload_command, &cursor_command, &quit_command})
        parser.add_subparser(*c);

    try
    {
        parser.parse_args(argc, argv);
    }
    catch (const std::exception &err)
    {
        std::cerr << err.what() << std::endl;
        std::cerr << parser;
        return 1;
    }

    if (!init_socket())
        return 1;

    auto send = [](const nlohmann::json &msg)
    {
        send_message(msg);
        return receive_message() ? 0 : 1;
    };

    // Queries and commands without arguments
    for (const char *name : {"windows", "activewindow", "outputs", "workspaces",
                             "reload", "quit", "cursor"})
        if (parser.is_subcommand_used(name))
            return send({{"command", name}});

    if (parser.is_subcommand_used("window"))
    {
        auto action = [&](const char *name, nlohmann::json extra = nlohmann::json::object())
        {
            nlohmann::json msg{{"command", "window"}, {"action", name}};
            msg.update(extra);
            return send(msg);
        };

        if (window_command.is_subcommand_used("focus"))
            return action("focus",
                          {{"direction", window_focus_command.get<std::string>(
                                             "direction")}});

        if (window_command.is_subcommand_used("move"))
            return action("move",
                          {{"direction", window_move_command.get<std::string>(
                                             "direction")}});

        if (window_command.is_subcommand_used("to-workspace"))
            return action("to-workspace",
                          {{"workspace", window_to_workspace_command.get<int>(
                                             "workspace")}});

        for (const char *name : {"close", "maximize", "fullscreen",
                                 "fake-fullscreen", "sticky", "floating",
                                 "swap-master"})
            if (window_command.is_subcommand_used(name))
                return action(name);

        // `window` on its own: no action was given
        std::cerr << window_command;
        return 1;
    }

    if (parser.is_subcommand_used("workspace"))
    {
        if (workspace_command.is_subcommand_used("show"))
            return send({{"command", "workspace"},
                         {"action", "show"},
                         {"workspace",
                          workspace_show_command.get<int>("workspace")}});

        for (const char *name : {"next", "prev"})
            if (workspace_command.is_subcommand_used(name))
                return send({{"command", "workspace"}, {"action", name}});

        std::cerr << workspace_command;
        return 1;
    }

    if (parser.is_subcommand_used("output"))
    {
        if (output_command.is_subcommand_used("focus"))
            return send({{"command", "output"},
                         {"action", "focus"},
                         {"direction",
                          output_focus_command.get<std::string>("direction")}});

        std::cerr << output_command;
        return 1;
    }

    if (parser.is_subcommand_used("layout"))
    {
        if (layout_command.is_subcommand_used("set"))
            return send({{"command", "layout"},
                         {"action", "set"},
                         {"name", layout_set_command.get<std::string>("name")}});

        for (const char *name : {"next", "prev"})
            if (layout_command.is_subcommand_used(name))
                return send({{"command", "layout"}, {"action", name}});

        std::cerr << layout_command;
        return 1;
    }

    return 0;
}

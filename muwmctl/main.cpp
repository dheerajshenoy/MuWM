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

    // windows
    argparse::ArgumentParser windows_command("windows");
    windows_command.add_description("List windows");

    // window
    argparse::ArgumentParser window_command("window");
    window_command.add_description("Window operations");

    argparse::ArgumentParser window_focus_command("focus");
    window_focus_command.add_description("Focus a window in a direction");
    window_focus_command.add_argument("direction")
        .choices("left", "right", "up", "down")
        .help("Direction to focus");

    argparse::ArgumentParser window_move_command("move");
    window_move_command.add_description("Move a window in a direction");

    argparse::ArgumentParser window_close_command("close");
    window_close_command.add_description("Close a window");

    argparse::ArgumentParser window_maximize_command("maximize");
    window_maximize_command.add_description("Maximize a window");

    argparse::ArgumentParser window_fullscreen_command("fullscreen");
    window_fullscreen_command.add_description("Toggle fullscreen on a window");

    argparse::ArgumentParser window_fake_fullscreen_command("fake-fullscreen");
    window_fake_fullscreen_command.add_description(
        "Toggle fake fullscreen on a window");

    argparse::ArgumentParser window_sticky_command("sticky");
    window_sticky_command.add_description("Toggle sticky on a window");

    argparse::ArgumentParser window_floating_command("floating");
    window_floating_command.add_description("Toggle floating on a window");

    argparse::ArgumentParser window_move_to_workspace_command(
        "move-to-workspace");
    window_move_to_workspace_command.add_description(
        "Move a window to a workspace");

    window_command.add_subparser(window_focus_command);
    window_command.add_subparser(window_move_command);
    window_command.add_subparser(window_close_command);
    window_command.add_subparser(window_maximize_command);
    window_command.add_subparser(window_fullscreen_command);
    window_command.add_subparser(window_fake_fullscreen_command);
    window_command.add_subparser(window_sticky_command);
    window_command.add_subparser(window_floating_command);
    window_command.add_subparser(window_move_to_workspace_command);

    // outputs
    argparse::ArgumentParser outputs_command("outputs");
    outputs_command.add_description("List outputs");

    argparse::ArgumentParser output_command("output");
    output_command.add_description("Output operations");

    argparse::ArgumentParser output_focus_command("focus");
    output_focus_command.add_description("Focus an output in a direction");

    // workspaces
    argparse::ArgumentParser workspaces_command("workspaces");
    workspaces_command.add_description("List workspaces");

    // activewindow
    argparse::ArgumentParser activewindow_command("activewindow");
    activewindow_command.add_description("Get the active window");

    // reload
    argparse::ArgumentParser reload_command("reload");
    reload_command.add_description("Reload the configuration");

    // quit
    argparse::ArgumentParser quit_command("quit");
    quit_command.add_description("Quit the compositor");

    // cursor
    argparse::ArgumentParser cursor_command("cursor");
    cursor_command.add_description("Get cursor information");

    parser.add_subparser(windows_command);
    parser.add_subparser(window_command);
    parser.add_subparser(outputs_command);
    parser.add_subparser(output_command);
    parser.add_subparser(workspaces_command);
    parser.add_subparser(activewindow_command);
    parser.add_subparser(reload_command);
    parser.add_subparser(cursor_command);
    parser.add_subparser(quit_command);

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

    if (parser.is_subcommand_used("windows"))
    {
        send_message({{"command", "windows"}});
        return receive_message() ? 0 : 1;
    }

    if (parser.is_subcommand_used("activewindow"))
    {
        send_message({{"command", "activewindow"}});
        return receive_message() ? 0 : 1;
    }

    if (parser.is_subcommand_used("outputs"))
    {
        send_message({{"command", "outputs"}});
        return receive_message() ? 0 : 1;
    }

    if (parser.is_subcommand_used("workspaces"))
    {
        send_message({{"command", "workspaces"}});
        return receive_message() ? 0 : 1;
    }

    if (parser.is_subcommand_used("reload"))
    {
        send_message({{"command", "reload"}});
        return receive_message() ? 0 : 1;
    }

    if (parser.is_subcommand_used("quit"))
    {
        send_message({{"command", "quit"}});
        return receive_message() ? 0 : 1;
    }

    if (parser.is_subcommand_used("cursor"))
    {
        send_message({{"command", "cursor"}});
        return receive_message() ? 0 : 1;
    }

    if (parser.is_subcommand_used("window"))
    {
        if (window_command.is_subcommand_used("focus"))
        {
            std::string direction
                = window_focus_command.get<std::string>("direction");
            send_message({{"command", "window"},
                          {"action", "focus"},
                          {"direction", direction}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("move"))
        {
            std::string direction
                = window_move_command.get<std::string>("direction");
            send_message({{"command", "window"},
                          {"action", "move"},
                          {"direction", direction}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("close"))
        {
            send_message({{"command", "window"}, {"action", "close"}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("maximize"))
        {
            send_message({{"command", "window"}, {"action", "maximize"}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("fullscreen"))
        {
            send_message({{"command", "window"}, {"action", "fullscreen"}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("fake-fullscreen"))
        {
            send_message(
                {{"command", "window"}, {"action", "fake_fullscreen"}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("sticky"))
        {
            send_message({{"command", "window"}, {"action", "sticky"}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("floating"))
        {
            send_message({{"command", "window"}, {"action", "floating"}});
            return receive_message() ? 0 : 1;
        }

        if (window_command.is_subcommand_used("to-workspace"))
        {
            int workspace
                = window_move_to_workspace_command.get<int>("workspace");
            send_message({{"command", "window"},
                          {"action", "to-workspace"},
                          {"workspace", workspace}});
            return receive_message() ? 0 : 1;
        }

        // `window` on its own: no action was given
        std::cerr << window_command;
        return 1;
    }

    if (parser.is_subcommand_used("output"))
    {
        if (output_command.is_subcommand_used("focus"))
        {
            std::string direction
                = output_focus_command.get<std::string>("direction");
            send_message({{"command", "output"},
                          {"action", "focus"},
                          {"direction", direction}});
            return receive_message() ? 0 : 1;
        }

        // `output` on its own: no action was given
        std::cerr << output_command;
        return 1;
    }

    if (parser.is_subcommand_used("layout"))
    {
    }

    return 0;
}

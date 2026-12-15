#include "argparse.hpp"
#include "nlohmann/json.hpp"

int
parse_args(argparse::ArgumentParser &parser)
{
    if (parser.is_subcommand_used("windows"))
    {
    }
    else
    {
        std::cerr << parser;
        return 1;
    }

    return 0;
}

int
main(int argc, char **argv)
{
    argparse::ArgumentParser parser("muwmctl", MUWMCTL_VERSION);

    // windows
    argparse::ArgumentParser windows_command("windows");
    windows_command.add_description("Manage windows");

    parser.add_subparser(windows_command);

    try
    {
        parser.parse_args(argc, argv);
    }
    catch (const std::runtime_error &err)
    {
        std::cerr << err.what() << std::endl;
        std::cerr << parser;
        return 1;
    }

    return parse_args(parser);
}

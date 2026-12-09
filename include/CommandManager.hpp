#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

// A named action. `arg` is whatever follows the name in the invocation
// ("spawn kitty -e htop" -> name "spawn", arg "kitty -e htop"); commands
// that take no argument ignore it.
struct Command
{
    std::string name;
    std::function<void(const std::string &arg)> action;
    std::string description;
};

class CommandManager
{
public:
    // Registers a command, replacing any with the same name
    void add(Command command);

    // nullptr if there is no such command
    const Command *find(const std::string &name) const;

    // Runs "name [arg...]". Returns false if the command doesn't exist
    bool run(const std::string &invocation) const;

    std::vector<const Command *> all() const;

private:
    std::unordered_map<std::string, Command> m_commands;
};

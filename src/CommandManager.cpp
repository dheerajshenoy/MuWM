#include "CommandManager.hpp"

#include <algorithm>

namespace
{
std::string
trim(const std::string &s)
{
    const auto first = s.find_first_not_of(" \t");
    if (first == std::string::npos)
        return {};
    const auto last = s.find_last_not_of(" \t");
    return s.substr(first, last - first + 1);
}
} // namespace

void
CommandManager::add(Command command)
{
    const std::string name = command.name;
    m_commands.insert_or_assign(name, std::move(command));
}

const Command *
CommandManager::find(const std::string &name) const
{
    const auto it = m_commands.find(name);
    return it == m_commands.end() ? nullptr : &it->second;
}

bool
CommandManager::run(const std::string &invocation) const
{
    const std::string line = trim(invocation);
    const auto space       = line.find_first_of(" \t");

    const std::string name = line.substr(0, space);
    const std::string arg
        = space == std::string::npos ? std::string{} : trim(line.substr(space));

    const Command *command = find(name);
    if (!command || !command->action)
        return false;

    command->action(arg);
    return true;
}

std::vector<const Command *>
CommandManager::all() const
{
    std::vector<const Command *> out;
    out.reserve(m_commands.size());
    for (const auto &[name, command] : m_commands)
        out.push_back(&command);
    std::ranges::sort(out, {}, &Command::name);
    return out;
}

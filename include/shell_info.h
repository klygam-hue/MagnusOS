#ifndef MAGNUS_SHELL_INFO_H
#define MAGNUS_SHELL_INFO_H
enum class ShellCommand {
#define SHELL_COMMAND(id, ...) id,
#include "shell_commands.def"
#undef SHELL_COMMAND
    Unknown
};
ShellCommand shell_command_lookup(const char *name);
void shell_info_command(unsigned argc, char **argv);
#endif

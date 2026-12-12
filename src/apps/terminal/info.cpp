#include "i18n.h"
#include "kernel.h"
#include "shell_info.h"

namespace {
struct CommandHelp {
    const char *name, *usage, *en;
};
constexpr CommandHelp commands[] = {
#define SHELL_COMMAND(id, name, usage, en) {name, usage, en},
#include "shell_commands.def"
#undef SHELL_COMMAND
};
constexpr unsigned command_count = sizeof(commands) / sizeof(commands[0]);
constexpr unsigned page_size = 12;
constexpr unsigned page_count = (command_count + page_size - 1) / page_size;
static_assert(command_count == unsigned(ShellCommand::Unknown) && page_count <= 9);

struct SubcommandHelp {
    ShellCommand command;
    const char *name, *alias, *args, *en;
};
#define SUB(command, name, args, en) {ShellCommand::command, name, nullptr, args, en}
#define ALIAS(command, name, alias, args, en) {ShellCommand::command, name, alias, args, en}
constexpr SubcommandHelp subcommands[] = {
    SUB(Users, "list", "", "Lists local accounts and their roles."),
    SUB(Users, "add", "<name> [user|admin]", "Adds a RAM account after password confirmation."),
    SUB(Users, "reset", "<name>", "Replaces another account's password after administrator verification."),
    SUB(Users, "remove", "<name>", "Deletes another local account and its RAM files."),
    SUB(Check, "updates", "[IPv4|serial]", "Checks the release catalog for MagnusOS and installed programs."),
    SUB(Kernel, "status", "", "Shows platform, memory, account and security status."),
    SUB(Kernel, "check", "", "Runs kernel and antivirus self-tests."),
    SUB(Kernel, "devices", "", "Lists detected hardware."),
    SUB(Kernel, "av", "[args]", "Runs av commands. See info av."),
    SUB(Antivirus, "on", "[all|ramfs|initfs|exec]", "Restores all checks or a single module."),
    SUB(Antivirus, "off", "[all|ramfs|initfs|exec]", "Disables automatic checks after confirmation until lock or logout."),
    SUB(Antivirus, "status", "", "Shows active checks and counters."),
    SUB(Antivirus, "scan", "[file]", "Scans one file or all RAMFS and initfs files."),
    SUB(Antivirus, "log", "", "Lists the last 16 rejected checks."),
    SUB(Antivirus, "test", "", "Checks detection with a harmless in-memory sample."),
    SUB(Lang, "list", "", "Lists available languages."),
    SUB(Lang, "en", "", "Switches output to English."),
    SUB(Settings, "help", "", "Shows settings syntax."),
    SUB(Settings, "show", "", "Prints the current profile."),
    SUB(Settings, "themes", "", "Lists available themes."),
    SUB(Settings, "theme", "<name>", "Applies a theme and replaces its palette."),
    SUB(Settings, "set", "<key> <value>", "Changes one setting."),
    SUB(Settings, "palette", "<0..15> <RRGGBB>", "Replaces one RGB palette entry."),
    SUB(Settings, "save", "<file>", "Writes the profile to a RAM file."),
    SUB(Settings, "load", "<file>", "Validates and applies a RAM profile."),
    SUB(Settings, "reset", "", "Restores factory settings for this session."),
    ALIAS(Net, "status", "stats", "", "Shows link, IPv4, DHCP and packet counters."),
    SUB(Net, "up", "[experimental]", "Enables Ethernet. RTL8168 requires experimental."),
    SUB(Net, "down", "", "Stops Ethernet and clears its IP configuration."),
    SUB(Net, "set", "<ip> <mask> <gateway> <dns>", "Sets static IPv4. DNS is stored only."),
    SUB(Net, "dhcp", "", "Requests an IPv4 lease from the DHCP server."),
    SUB(Net, "ping", "<ip>", "Queues an ICMP echo. See net stats for replies."),
    SUB(Net, "help", "", "Shows Ethernet command syntax."),
    SUB(Router, "status", "", "Shows the local gateway and link state."),
    ALIAS(Router, "devices", "neighbors", "", "Shows recently observed ARP neighbors."),
    SUB(Router, "scan", "", "Starts ARP discovery on the configured private subnet."),
    SUB(Router, "stop", "", "Stops discovery and keeps the observations."),
    SUB(Router, "forget", "", "Stops discovery and clears observations."),
    SUB(Router, "ping", "", "Queues an ICMP echo to the local gateway."),
    SUB(Router, "gateway", "[<ip>]", "Shows or changes the gateway on this OS."),
    SUB(Router, "help", "", "Shows local router diagnostics."),
    SUB(Modem, "status", "", "Shows whether the serial modem is attached."),
    SUB(Modem, "attach", "com2", "Enables AT and GNSS reception on COM2."),
    SUB(Modem, "detach", "", "Stops listening and clears the GNSS fix."),
    SUB(Modem, "query", "<sim|signal|registration|lte|4g|5g|operator|attached|ip|contexts|data>",
        "Reads SIM, signal, network registration, access technology or modem data contexts."),
    SUB(Modem, "apn", "<CID 1..255> <APN>", "Configures the modem's IPv4 data context."),
    SUB(Modem, "data", "<on|off> <CID 1..255>", "Requests activation or deactivation of a modem data context."),
    SUB(Modem, "help", "", "Shows serial modem syntax."),
    SUB(Bluetooth, "attach", "com3 [no-flow]", "Initializes a preconfigured Bluetooth HCI H4 UART controller."),
    SUB(Bluetooth, "detach", "", "Stops scanning, closes COM3 and clears observations."),
    SUB(Bluetooth, "status", "", "Shows the controller and scan state."),
    SUB(Bluetooth, "scan", "[1..15]", "Listens for BLE advertisements for the specified number of seconds."),
    SUB(Bluetooth, "devices", "", "Lists BLE addresses and signal levels from the latest scan."),
    SUB(Bluetooth, "stop", "", "Stops discovery and keeps the observations."),
    SUB(Bluetooth, "help", "", "Shows Bluetooth command syntax."),
    SUB(Location, "clear", "", "Forgets the last stored position."),
    SUB(Location, "feed", "<RMC>", "Parses a test NMEA RMC sentence."),
    ALIAS(Audio, "status", "devices", "", "Shows output, playback and controller status."),
    SUB(Audio, "use", "<off|speaker|ac97>", "Switches output or disables it."),
    SUB(Audio, "volume", "<0..100>", "Sets the output level."),
    SUB(Audio, "mute", "<on|off>", "Toggles mute without changing the volume setting."),
    SUB(Audio, "tone", "<Hz> <ms>", "Plays a 20..12000 Hz tone for 1..5000 ms."),
    SUB(Audio, "play", "<file.wav>", "Plays PCM WAV from RAM through AC'97."),
    SUB(Audio, "stop", "", "Stops playback and keeps the selected output."),
    SUB(Audio, "help", "", "Shows audio command syntax."),
    SUB(Devices, "list", "[all|net|audio|display|storage|usb|bridge] [page]",
        "Lists PCI devices by class and page."),
    SUB(Devices, "show", "<bb:ss.f>", "Shows details for a hexadecimal PCI address."),
    SUB(Devices, "drivers", "", "Shows network and audio driver status."),
    SUB(Devices, "refresh", "", "Reads PCI inventory again."),
    SUB(Devices, "net", "[<operation>]", "Passes the operation to net. See info net."),
    SUB(Devices, "router", "[<operation>]", "Passes the operation to router. See info router."),
    SUB(Devices, "help", "", "Shows device manager syntax."),
    SUB(Linux, "help", "", "Shows Linux compatibility commands."),
    SUB(Linux, "status", "", "Shows available ELF execution and graphics support."),
    SUB(Linux, "files", "", "Lists files embedded in the read-only initfs."),
    SUB(Linux, "inspect", "<path>", "Checks an ELF file without executing it."),
    SUB(Linux, "run", "<path> [<args> ...]", "Runs an ELF in the foreground. Ctrl+C ends it."),
    SUB(Linux, "limit", "[<0..3600>]", "Shows or sets the default CPU limit. 0 disables it."),
    SUB(Process, "list", "", "Lists processes and system components."),
    SUB(Process, "info", "<PID|service>", "Shows process usage or service details."),
    SUB(Process, "log", "<PID>", "Prints the last 1024 bytes of process output."),
    SUB(Process, "start", "<path|service> [<args> ...]",
        "Starts an ELF in the background or starts a service."),
    SUB(Process, "stop", "<PID|service>", "Terminates a task or stops a service."),
    SUB(Process, "pause", "<PID>", "Pauses a task and keeps its memory."),
    SUB(Process, "resume", "<PID>", "Returns a paused task to the run queue."),
    SUB(Process, "kill", "<PID>", "Forces a task to exit and releases its memory."),
    SUB(Process, "confirm", "<number>", "Applies the pending action after its warning."),
    SUB(Process, "cancel", "", "Cancels the pending action."),
    SUB(TaskManager, "overview", "", "Shows process activity and memory usage."),
    SUB(TaskManager, "processes", "", "Shows process states, CPU share and memory."),
    SUB(TaskManager, "services", "", "Shows the state of all system components."),
    SUB(TaskManager, "performance", "", "Shows CPU use by tasks, managed RAM and uptime."),
    SUB(TaskManager, "sort", "<pid|cpu|memory>", "Orders process rows by PID, CPU share or RAM."),
    SUB(TaskManager, "watch", "", "Refreshes the current view until the next keystroke."),
    SUB(TaskManager, "reboot", "", "Requests a confirmed reboot if supported."),
    SUB(TaskManager, "shutdown", "", "Requests a confirmed system halt."),
    SUB(Process, "restart", "<PID>", "Starts the same program and arguments under a new PID."),
    SUB(Process, "fg", "<PID>", "Gives a ready task the terminal. Ctrl+C ends it."),
    SUB(Process, "priority", "<PID> <1..4>", "Sets the length of the task's CPU slice."),
    SUB(Process, "limit", "<PID> <0..3600>", "Sets this task's CPU time limit. 0 disables it."),
    SUB(Process, "help", "", "Shows process and service syntax."),
    SUB(Fault, "null", "", "Tests protection of address zero."),
    SUB(Fault, "ro", "", "Tests write protection of kernel code."),
    SUB(Fault, "stack", "", "Tests the guard page below the kernel stack."),
    SUB(Fault, "nx", "", "Tests the ban on execution from the heap."),
};
#undef ALIAS
#undef SUB


void print_line(const char *text) {
    console_write(text);
    console_putc('\n');
}

void usage() {
    console_message("Use info <command> [<subcommand>] or info <1..");
    console_uint(page_count, 10);
    console_write(">.\n");
}

void catalogue(unsigned first, unsigned end) {
    for (unsigned i = first; i < end && i < command_count; ++i) {
        console_write(commands[i].name);
        console_write(" - ");
        print_line(commands[i].en);
    }
    usage();
}

ShellCommand canonical(ShellCommand command) {
    if (command == ShellCommand::Language)
        return ShellCommand::Lang;
    if (command == ShellCommand::Ps)
        return ShellCommand::Process;
    return command;
}

bool subcommand_matches(const SubcommandHelp &sub, ShellCommand command) {
    if (command == ShellCommand::Kernel && (sub.command == ShellCommand::Process ||
        sub.command == ShellCommand::TaskManager)) return true;
    return sub.command == canonical(command) ||
           (command == ShellCommand::TaskManager && sub.command == ShellCommand::Process);
}

void notes(ShellCommand command) {
    using C = ShellCommand;
    switch (command) {
    case C::Antivirus:
        print_line("ramfs = writes, initfs = reads, exec = launches. Manual scans stay available.");
        break;
    case C::Fault:
#ifdef MAGNUS_SERIAL_PORT
        console_message("Fault probes require a protected MMU port.");
        console_putc('\n');
#else
        console_message("This test stops the system. Unsaved RAM data will be lost.\n");
#endif
        break;
    case C::Reboot:
#ifdef MAGNUS_ARM64
        console_message("The ARM64 port has no reset driver.\n");
#endif
        break;
    case C::Shutdown:
        console_message("The machine remains powered. RAM files are volatile.\n");
        break;
#ifdef MAGNUS_ARM64
    case C::Net:
    case C::Router:
    case C::Modem:
    case C::Bluetooth:
    case C::Location:
    case C::Audio:
        console_message("This driver is unavailable on ARM64.\n");
        break;
    case C::Devices:
        console_message("On ARM64, this command reports the boot hardware summary.\n");
        break;
#endif
    case C::Linux:
    case C::Process:
    case C::TaskManager:
        console_message("User ELF execution is available only for supported x86-64 binaries.\n");
        break;
    case C::List:
    case C::Read:
    case C::Touch:
    case C::Write:
    case C::Remove:
        console_message(
            "RAM files are lost on reboot. Limit: 16 files, up to 2047 bytes of text each.\n");
        break;
    default:
        break;
    }
}

void subcommand_notes(const SubcommandHelp &sub) {
    if (sub.command == ShellCommand::Settings && !strcmp(sub.name, "set")) {
        console_message("theme: name | foreground/background/accent: 0..15\n");
        console_message("scale: 0 (auto) or 1..3 | welcome: on/off\n");
        console_message("language: en | prompt: text | palette0..15: RRGGBB\n");
    } else if (sub.command == ShellCommand::Process && !strcmp(sub.name, "start")) {
        print_line("proc start network [experimental] | router | modem com2");
        print_line("proc start audio tone <Hz> <ms> | audio play <file.wav>");
        print_line("proc start bluetooth com3 [no-flow]");
    } else if (sub.command == ShellCommand::Process && !strcmp(sub.name, "kill")) {
        console_message("Use kill all to select all running or paused user processes. Confirm before applying.\n");
    } else if (sub.command == ShellCommand::Process &&
               (!strcmp(sub.name, "stop") || !strcmp(sub.name, "pause") ||
                !strcmp(sub.name, "restart") || !strcmp(sub.name, "limit"))) {
        console_message("Read the warning and use confirm if the manager requests it.\n");
    }
}
} // namespace

ShellCommand shell_command_lookup(const char *name) {
    for (unsigned i = 0; i < command_count; ++i)
        if (!strcmp(name, commands[i].name))
            return static_cast<ShellCommand>(i);
    return ShellCommand::Unknown;
}

void shell_info_command(unsigned argc, char **argv) {
    if (argc == 1) {
        catalogue(0, command_count);
        return;
    }
    if (argc > 3) {
        usage();
        return;
    }
    if (argc == 2 && argv[1][0] >= '1' && argv[1][0] < int('1' + page_count) && !argv[1][1]) {
        const unsigned page = unsigned(argv[1][0] - '1');
        catalogue(page * page_size, (page + 1) * page_size);
        return;
    }
    const ShellCommand command = shell_command_lookup(argv[1]);
    if (command == ShellCommand::Unknown) {
        console_message("Unknown command. Use info for the command list.\n");
        return;
    }
    const auto &item = commands[unsigned(command)];
    if (argc == 3) {
        for (const auto &sub : subcommands) {
            if (!subcommand_matches(sub, command))
                continue;
            if (strcmp(argv[2], sub.name) && (!sub.alias || strcmp(argv[2], sub.alias)))
                continue;
            console_write(item.name);
            console_write(" ");
            console_write(argv[2]);
            if (*sub.args) {
                console_write(" ");
                console_write(sub.args);
            }
            console_putc('\n');
            print_line(sub.en);
            subcommand_notes(sub);
            notes(command);
            return;
        }
        console_message("Unknown subcommand. Use info with just the command name.\n");
        return;
    }
    print_line(item.usage);
    print_line(item.en);
    for (const auto &sub : subcommands) {
        if (!subcommand_matches(sub, command))
            continue;
        console_write(sub.name);
        if (sub.alias) {
            console_write("/");
            console_write(sub.alias);
        }
        console_write(" - ");
        print_line(sub.en);
    }
    notes(command);
}

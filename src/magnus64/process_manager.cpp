#include "process_manager.h"
#include "radio.h"
#include "audio.h"
#include "devices.h"
#include "graphics.h"
#include "i18n.h"
#include "kernel.h"
#include "linux_compat.h"
#include "location.h"
#include "net.h"
#include "platform.h"
#include "settings.h"

namespace {
enum Service {
    Kernel,
    Memory,
    Timer,
    Keyboard,
    Serial,
    Terminal,
    Display,
    Devices,
    Ramfs,
    Initfs,
    Settings,
    Loader,
    Network,
    Router,
    Modem,
    Audio
};
const char *const names[] = {"kernel",  "memory",  "timer", "keyboard", "serial",   "terminal",
                             "display", "devices", "ramfs", "initfs",   "settings", "loader",
                             "network", "router",  "modem", "audio"};
constexpr unsigned service_count = sizeof(names) / sizeof(names[0]);

void say(const char *text) {
    console_message(text);
    console_putc('\n');
}

bool number(const char *text, unsigned &out) {
    if (!*text)
        return false;
    unsigned value = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9')
            return false;
        unsigned digit = unsigned(*text - '0');
        if (value > (0x7fffffffu - digit) / 10u)
            return false;
        value = value * 10u + digit;
    }
    out = value;
    return true;
}

int service_id(const char *text) {
    unsigned id;
    if (number(text, id) && id && id <= service_count)
        return int(id - 1);
    for (unsigned i = 0; i < service_count; ++i) {
        if (!strcmp(text, names[i]))
            return int(i);
    }
    return -1;
}

const char *service_state(Service service) {
#ifdef MAGNUS_ARM64
    if (service == Keyboard)
        return "unavailable";
    if (service >= Network && service <= Audio)
        return "unavailable";
#else
    if (service == Network || service == Router) {
        unsigned network = network_service_state();
        if (!(network & NETWORK_FOUND))
            return "unavailable";
        return network & (service == Network ? NETWORK_UP : NETWORK_DISCOVERY) ? "active" : "idle";
    }
    if (service == Modem)
        return mobile_service_active() ? "active" : "idle";
    if (service == Audio)
        return audio_service_active() ? "active" : "idle";
#endif
    return "protected";
}

void show_service(Service service) {
    console_uint(unsigned(service) + 1, 10);
    console_write("  ");
    console_write(names[service]);
    console_write("  ");
    say(service_state(service));
}

void show_task(const LxTaskInfo &task, bool detail) {
    console_uint(task.pid, 10);
    console_write("  ");
    console_write(task.path);
    console_write("  ");
    console_message(task.state == LX_READY    ? "ready"
                    : task.state == LX_PAUSED ? "paused"
                                              : "exited");
    if (task.state == LX_EXITED) {
        console_message(" exit=");
        if (task.status < 0)
            console_putc('-');
        console_uint(task.status < 0 ? uint64_t(-int64_t(task.status)) : uint64_t(task.status), 10);
    }
    if (detail) {
        console_message(" cpu ticks=");
        console_uint(task.cpu_ticks, 10);
        console_message(" memory pages=");
        console_uint(task.mapped_pages, 10);
        console_message(" priority=");
        console_uint(task.priority, 10);
        console_message(" cpu limit (s)=");
        console_uint(task.limit, 10);
    }
    console_putc('\n');
}

void show_list() {
    say("ID   SYSTEM COMPONENT   STATE");
    for (unsigned i = 0; i < service_count; ++i)
        show_service(static_cast<Service>(i));
    say("PID  USER PROCESS       STATE");
    LxTaskInfo task;
    bool found = false;
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        if (lx_task_info(i, &task)) {
            show_task(task, false);
            found = true;
        }
    }
    if (!found)
        say("No user process records.");
}

/* Reuse driver commands, including their validation and DMA shutdown behavior. */
void service_call(void (*command)(unsigned, char **), const char *name, const char *operation,
                  unsigned argc = 0, char **argv = nullptr) {
    char *args[12] = {const_cast<char *>(name), const_cast<char *>(operation)};
    for (unsigned i = 0; i < argc; ++i)
        args[i + 2] = argv[i];
    command(argc + 2, args);
}

void service_info(Service service) {
    show_service(service);
    switch (service) {
    case Memory:
        platform_memory();
        break;
    case Timer:
        platform_uptime();
        break;
    case Display:
        graphics_command();
        break;
    case Devices:
        service_call(devices_command, "devices", "list");
        break;
    case Loader:
        service_call(linux_command, "linux", "status");
        break;
    case Network:
        service_call(network_command, "net", "status");
        break;
    case Router:
        service_call(router_command, "router", "status");
        break;
    case Modem:
        service_call(mobile_command, "modem", "status");
        break;
    case Audio:
        service_call(audio_command, "audio", "status");
        break;
    default:
        break;
    }
}

void service_stop(Service service) {
    if (service < Network) {
        say("Core component is protected.");
        return;
    }
#ifdef MAGNUS_ARM64
    say("Service unavailable on this architecture.");
    return;
#endif
    switch (service) {
    case Network:
        service_call(network_command, "net", "down");
        break;
    case Router:
        service_call(router_command, "router", "stop");
        break;
    case Modem:
        service_call(mobile_command, "modem", "detach");
        break;
    case Audio:
        service_call(audio_command, "audio", "stop");
        break;
    default:
        break;
    }
}

void service_start(Service service, unsigned argc, char **argv) {
    if (service < Network) {
        say("Core component is protected.");
        return;
    }
#ifdef MAGNUS_ARM64
    say("Service unavailable on this architecture.");
    return;
#endif
    if (service == Network && (!argc || (argc == 1 && !strcmp(argv[0], "experimental")))) {
        service_call(network_command, "net", "up", argc, argv);
    } else if (service == Router && !argc) {
        service_call(router_command, "router", "scan");
    } else if (service == Modem && argc == 1 && !strcmp(argv[0], "com2")) {
        service_call(mobile_command, "modem", "attach", argc, argv);
    } else if (service == Audio && argc == 3 && !strcmp(argv[0], "tone")) {
        service_call(audio_command, "audio", "tone", 2, argv + 1);
    } else if (service == Audio && argc == 2 && !strcmp(argv[0], "play")) {
        const void *data;
        size_t bytes;
        if (shell_read_file(argv[1], &data, &bytes) && audio_play_wav(data, bytes)) {
            say("WAV playback started");
        } else {
            say("error: audio playback unavailable; check device, driver and PCM WAV "
                "format");
        }
    } else {
        say("proc start network [experimental] | router | modem com2");
        say("proc start audio tone <Hz> <ms> | audio play <file.wav>");
    }
}

void result(int value, const char *prefix) {
    if (value < 0) {
        console_message("Process operation failed, errno: ");
        console_uint(unsigned(-value), 10);
    } else {
        console_message(prefix);
        console_uint(unsigned(value), 10);
    }
    console_putc('\n');
}

void help() {
    say("ps | proc list | proc info <PID|service> | proc log <PID>");
    say("proc start /bin/file [args] | proc start <service> [args]");
    say("proc pause <PID> | resume <PID> | stop <PID|service> | kill <PID>");
    say("proc restart <PID> | fg <PID> | priority <PID> <1..4> | limit <PID> "
        "<0..3600>");
    say("Use Ctrl+C to terminate a foreground process.");
}
} // namespace

extern "C" void process_services_poll(int) {
#ifndef MAGNUS_ARM64
    network_poll();
    mobile_poll();
    bluetooth_poll();
    audio_poll();
#endif
}

extern "C" void process_command(unsigned argc, char **argv) {
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "list"))) {
        show_list();
        return;
    }
    if (argc < 3) {
        help();
        return;
    }
    const char *op = argv[1], *target = argv[2];
    int service = service_id(target);
    if (service >= 0) {
        auto id = static_cast<Service>(service);
        if (!strcmp(op, "info") && argc == 3)
            service_info(id);
        else if (!strcmp(op, "stop") && argc == 3)
            service_stop(id);
        else if (!strcmp(op, "start"))
            service_start(id, argc - 3, argv + 3);
        else if (id < Network)
            say("Core component is protected.");
        else
            say("Use proc info, start or stop for a system service.");
        return;
    }
    if (!strcmp(op, "start")) {
        result(lx_spawn(target, argc - 2, argv + 2), "Started process PID ");
        return;
    }
    unsigned pid;
    if (!number(target, pid)) {
        say("Unknown process or system component.");
        return;
    }
    LxTaskInfo task;
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        if (lx_task_info(i, &task) && task.pid == pid) {
            if (!strcmp(op, "info") && argc == 3)
                show_task(task, true);
            else if (!strcmp(op, "log") && argc == 3) {
                if (lx_task_log(pid, console_putc) == 0)
                    say("Process log is empty.");
                else
                    console_putc('\n');
            } else if (!strcmp(op, "fg") && argc == 3) {
                result(lx_foreground(pid), "Linux exit status: ");
            } else if (!strcmp(op, "restart") && argc == 3) {
                result(lx_restart(pid), "Started process PID ");
            } else {
                unsigned action, value = 0;
                if (argc == 3 && !strcmp(op, "pause"))
                    action = LX_TASK_PAUSE;
                else if (argc == 3 && !strcmp(op, "resume"))
                    action = LX_TASK_RESUME;
                else if (argc == 3 && (!strcmp(op, "kill") || !strcmp(op, "stop")))
                    action = LX_TASK_KILL;
                else if (argc == 4 && !strcmp(op, "priority") && number(argv[3], value))
                    action = LX_TASK_PRIORITY;
                else if (argc == 4 && !strcmp(op, "limit") && number(argv[3], value))
                    action = LX_TASK_LIMIT;
                else {
                    help();
                    return;
                }
                say(lx_task_control(pid, action, value)
                        ? "Process updated."
                        : "Process operation rejected: check the state and value.");
            }
            return;
        }
    }
    say("Unknown process or system component.");
}

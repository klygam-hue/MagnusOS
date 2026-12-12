#include "process_manager.h"
#include "antivirus.h"
#include "sha256.h"
#include "radio.h"
#include "accounts.h"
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
    Audio,
    Bluetooth,
    Antivirus
};
const char *const names[] = {"kernel",  "memory",  "timer", "keyboard", "serial",   "terminal",
                             "display", "devices", "ramfs", "initfs",   "settings", "loader",
                             "network", "router",  "modem", "audio",    "bluetooth", "antivirus"};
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
#if defined(MAGNUS_ARM64) || defined(MAGNUS_SERIAL_PORT)
#ifdef MAGNUS_SERIAL_PORT
    if (service == Display || service == Loader)
        return "unavailable";
#endif
    if (service == Keyboard)
        return "unavailable";
    if ((service >= Network && service <= Audio) || service == Bluetooth)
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
    if (service == Bluetooth) {
        int state = bluetooth_service_state();
        return state == 2 ? "scanning" : state == 1 ? "attached" : "idle";
    }
#endif
    if (service == Antivirus)
        return av_enabled() == AV_ALL ? "active" : av_enabled() ? "partial" : "off";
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

/* Use the drivers’ validated commands and DMA shutdown procedures. */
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
    case Kernel:
        platform_version();
        platform_cpu();
        break;
    case Antivirus:
        service_call(av_command, "av", "status");
        break;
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
    case Bluetooth:
        service_call(bluetooth_command, "bluetooth", "status");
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
#if defined(MAGNUS_ARM64) || defined(MAGNUS_SERIAL_PORT)
    if (!strcmp(service_state(service), "unavailable")) {
        say("Service unavailable on this architecture.");
        return;
    }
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
    case Bluetooth:
        service_call(bluetooth_command, "bluetooth", "detach");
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
#if defined(MAGNUS_ARM64) || defined(MAGNUS_SERIAL_PORT)
    if (!strcmp(service_state(service), "unavailable")) {
        say("Service unavailable on this architecture.");
        return;
    }
#endif
    if (service == Network && (!argc || (argc == 1 && !strcmp(argv[0], "experimental")))) {
        service_call(network_command, "net", "up", argc, argv);
    } else if (service == Router && !argc) {
        service_call(router_command, "router", "scan");
    } else if (service == Modem && argc == 1 && !strcmp(argv[0], "com2")) {
        service_call(mobile_command, "modem", "attach", argc, argv);
    } else if (service == Bluetooth && (argc == 1 || argc == 2)) {
        service_call(bluetooth_command, "bluetooth", "attach", argc, argv);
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
        say("proc start bluetooth com3 [no-flow]");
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

enum class View { None, Overview, Tasks, Services, Performance };
enum class Order { Pid, Cpu, Memory };
View active_view;
Order order;
bool watching;
uint64_t last_draw;

struct CpuSample {
    uint64_t ticks;
    unsigned pid, percent;
};
CpuSample samples[LX_TASK_SLOTS];
uint64_t sampled_at, sampled_total;
unsigned user_cpu;
bool sampling, cpu_known;

unsigned percent(uint64_t amount, uint64_t total) {
    if (!total) return 0;
    return amount >= total ? 100 : unsigned(amount * 100 / total);
}

void sample_cpu() {
    uint64_t now = timer_ticks();
    uint64_t interval = now - sampled_at;
    if (sampling && interval < 100) return;
    uint64_t total = lx_cpu_ticks_total();
    cpu_known = sampling;
    user_cpu = cpu_known ? percent(total - sampled_total, interval) : 0;
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        LxTaskInfo task;
        if (lx_task_info(i, &task)) {
            uint64_t before = samples[i].pid == task.pid ? samples[i].ticks : 0;
            samples[i] = {task.cpu_ticks, task.pid, cpu_known ? percent(task.cpu_ticks - before, interval) : 0};
        } else samples[i] = {};
    }
    sampling = true;
    sampled_at = now;
    sampled_total = total;
}

void value_width(uint64_t n, unsigned width) {
    unsigned digits = 1;
    for (uint64_t v = n; v >= 10; v /= 10) ++digits;
    console_uint(n, 10);
    for (; digits < width; ++digits) console_putc(' ');
}

void path_width(const char *path) {
    constexpr unsigned width = 25;
    unsigned n = 0;
    for (; n < width - 1 && path[n]; ++n) console_putc(path[n]);
    console_putc(path[n] ? '~' : ' ');
    for (++n; n < width; ++n) console_putc(' ');
}

void show_tasks() {
    struct Row { LxTaskInfo task; int cpu; };
    Row rows[LX_TASK_SLOTS];
    unsigned count = 0;
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        LxTaskInfo task;
        if (!lx_task_info(i, &task)) continue;
        int cpu = cpu_known && samples[i].pid == task.pid ? int(samples[i].percent) : -1;
        rows[count++] = {task, cpu};
    }
    // PID breaks ties when sorting the bounded task list.
    auto precedes = [](const Row &a, const Row &b) {
        if (order == Order::Cpu && a.cpu != b.cpu) return a.cpu > b.cpu;
        if (order == Order::Memory && a.task.mapped_pages != b.task.mapped_pages)
            return a.task.mapped_pages > b.task.mapped_pages;
        return a.task.pid < b.task.pid;
    };
    for (unsigned i = 1; i < count; ++i) {
        Row row = rows[i];
        unsigned j = i;
        for (; j && precedes(row, rows[j - 1]); --j) rows[j] = rows[j - 1];
        rows[j] = row;
    }
    say("PID         Program                  CPU     KiB    State");
    for (unsigned i = 0; i < count; ++i) {
        const auto &task = rows[i].task;
        int cpu = rows[i].cpu;
        value_width(task.pid, 12);
        path_width(task.path);
        if (cpu >= 0) {
            console_uint(unsigned(cpu), 10);
            console_putc('%');
            unsigned digits = cpu >= 100 ? 3 : cpu >= 10 ? 2 : 1;
            for (unsigned j = digits + 1; j < 8; ++j) console_putc(' ');
        } else console_write("  -     ");
        value_width(uint64_t(task.mapped_pages) * 4, 7);
        say(task.state == LX_READY ? "ready" : task.state == LX_PAUSED ? "paused" : "exited");
    }
    if (!count) say("No user process records.");
}

void meter(const char *label, unsigned usage) {
    console_message(label);
    console_write(" [");
    for (unsigned i = 0; i < 20; ++i) console_putc(i < usage / 5 ? '#' : '.');
    console_write("] ");
    console_uint(usage, 10);
    console_write("%\n");
}

void show_performance() {
    if (cpu_known) meter("CPU (user tasks)", user_cpu);
    else say("CPU (user tasks): collecting a sample");
    uint64_t total = memory_total_pages(), free = memory_free_pages();
    meter("Managed RAM", percent(total - free, total));
    platform_memory();
    platform_uptime();
}

void render(View view, bool interactive) {
    sample_cpu();
    if (interactive) console_clear();
    console_color(settings_accent_color());
    switch (view) {
    case View::Overview: say("Task Manager / Overview"); break;
    case View::Tasks: say("Task Manager / Processes"); break;
    case View::Services: say("Task Manager / Services"); break;
    case View::Performance: say("Task Manager / Performance"); break;
    default: break;
    }
    console_color(settings_text_color());
    if (interactive) say("1 Overview  2 Processes  3 Services  4 Performance");
    if (view == View::Overview || view == View::Performance) show_performance();
    if (view == View::Overview || view == View::Tasks) show_tasks();
    if (view == View::Services) {
        say("ID   SYSTEM COMPONENT   STATE");
        for (unsigned i = 0; i < service_count; ++i) show_service(static_cast<Service>(i));
    }
    if (interactive)
        say(watching ? "Live every second. Press a key to pause."
                     : "r Refresh  watch Live  help Commands  q Exit");
    last_draw = timer_ticks();
}

enum class Action {
    None, Shell, AvOff, StopService, ExperimentalNetwork, Kill, Pause, Limit, Restart, KillAll, Reboot, Halt
};
struct Pending {
    Action action;
    unsigned target, value, owner, token;
    uint64_t expires;
    unsigned count, pids[LX_TASK_SLOTS];
    char input[256];
};
Pending pending;
unsigned sequence;

void request(Action action, unsigned target = 0, unsigned value = 0,
             const char *input = nullptr, const char *warning = nullptr) {
    if (action != Action::KillAll) pending = {};
    if (++sequence > 0x7fffffffu) sequence = 1;
    pending.action = action;
    pending.target = target;
    pending.value = value;
    pending.owner = accounts_id();
    pending.token = sequence;
    pending.expires = timer_ticks() + 3000;
    console_color(0x0e);
    switch (action) {
    case Action::Shell:
        memcpy(pending.input, input, target);
        say(warning);
        console_write("> ");
        console_write(pending.input);
        console_putc('\n');
        break;
    case Action::AvOff:
        say("Warning: unchecked files may contain threats. Disabling checks for:");
        if (target & AV_RAMFS) say("RAMFS writes");
        if (target & AV_INITFS) say("initfs reads");
        if (target & AV_EXEC) say("ELF launches");
        break;
    case Action::StopService:
        if (target == Network) say("Stopping Ethernet clears the current IPv4 configuration.");
        if (target == Modem) say("Disconnecting the modem clears the stored GNSS fix.");
        if (target == Bluetooth) say("Disconnecting Bluetooth clears the discovery list.");
        console_message("Warning: this stops the service and may interrupt its work: ");
        console_write(names[target]);
        console_putc('\n');
        break;
    case Action::ExperimentalNetwork:
        say("Warning: the experimental network driver can make the system unstable.");
        break;
    case Action::Kill: case Action::Restart:
        say("Warning: this ends the current process. Unsaved work may be lost.");
        break;
    case Action::Pause:
        say("Warning: this suspends the process until you resume it.");
        break;
    case Action::Limit:
        say(value ? "Warning: the shorter CPU limit can terminate this process."
                  : "Warning: the process will have no CPU time limit.");
        break;
    case Action::KillAll:
        console_message("Warning: all selected processes will stop. Unsaved work may be lost. Count: ");
        console_uint(pending.count, 10);
        console_putc('\n');
        console_write("PID:");
        for (unsigned i = 0; i < pending.count; ++i) {
            console_putc(' ');
            console_uint(pending.pids[i], 10);
        }
        console_putc('\n');
        break;
    case Action::Halt: case Action::Reboot:
        say("Warning: the system will stop. Files stored in RAM will be lost.");
        break;
    default: break;
    }
    if (action == Action::Kill || action == Action::Restart || action == Action::Pause || action == Action::Limit) {
        console_write("PID: ");
        console_uint(target, 10);
        console_putc('\n');
    }
    console_color(settings_text_color());
    console_message("Confirm within 30 seconds with ");
    console_write(active_view != View::None || action == Action::Shell || action == Action::AvOff ? "confirm " : "proc confirm ");
    console_uint(pending.token, 10);
    console_putc('\n');
}

void report_control(unsigned pid, unsigned action, unsigned value = 0) {
    say(lx_task_control(pid, action, value)
            ? "Process updated."
            : "Process operation rejected: check the state and value.");
}

void power(bool reboot) {
    bluetooth_shutdown();
    mobile_shutdown();
    audio_stop();
    if (reboot) platform_reboot();
    else platform_halt();
}

void confirm(const char *text) {
    unsigned token;
    bool privileged = pending.action != Action::Shell || pending.value;
    if (!accounts_ready() || (privileged && !accounts_admin()) || pending.action == Action::None ||
        pending.owner != accounts_id() || timer_ticks() >= pending.expires) {
        pending = {};
        say("No current action to confirm.");
        return;
    }
    if (!number(text, token) || token != pending.token) {
        say("Confirmation number does not match.");
        return;
    }
    Pending action = pending;
    pending = {};
    switch (action.action) {
    case Action::Shell:
        shell_confirmed(action.input, action.target);
        secure_erase(action.input, sizeof(action.input));
        break;
    case Action::AvOff:
        av_set_enabled(av_enabled() & ~action.target);
        service_call(av_command, "av", "status");
        break;
    case Action::StopService:
        service_stop(static_cast<Service>(action.target));
        break;
    case Action::ExperimentalNetwork: {
        char *option = const_cast<char *>("experimental");
        service_start(Network, 1, &option);
        break;
    }
    case Action::Kill: report_control(action.target, LX_TASK_KILL); break;
    case Action::Pause: report_control(action.target, LX_TASK_PAUSE); break;
    case Action::Limit: report_control(action.target, LX_TASK_LIMIT, action.value); break;
    case Action::Restart: result(lx_restart(action.target), "Started process PID "); break;
    case Action::KillAll: {
        unsigned ended = 0;
        for (unsigned i = 0; i < action.count; ++i)
            ended += lx_task_control(action.pids[i], LX_TASK_KILL, 0) != 0;
        result(int(ended), "Processes stopped: ");
        break;
    }
    case Action::Reboot: power(true); break;
    case Action::Halt: power(false); break;
    default: break;
    }
}

void request_all() {
    pending = {};
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        LxTaskInfo task;
        if (lx_task_info(i, &task) && task.state != LX_EXITED) pending.pids[pending.count++] = task.pid;
    }
    if (pending.count) request(Action::KillAll);
    else say("No running or paused user processes.");
}

void help() {
    say("ps | proc list | proc info <PID|service> | proc log <PID>");
    say("proc start /bin/file [args] | proc start <service> [args]");
    say("proc pause <PID> | resume <PID> | stop <PID|service> | kill <PID>");
    say("proc restart <PID> | fg <PID> | priority <PID> <1..4> | limit <PID> "
        "<0..3600>");
    say("proc kill all | confirm <number> | cancel");
    say("Use Ctrl+C to terminate a foreground process.");
}
} // namespace

extern "C" void process_services_poll(int) {
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
    network_poll();
    mobile_poll();
    bluetooth_poll();
    audio_poll();
#endif
    if (active_view != View::None) sample_cpu();
}

extern "C" void process_request_av_off(unsigned mask) {
    if (accounts_admin() && mask && mask <= AV_ALL) request(Action::AvOff, mask);
}

extern "C" void process_request_shell(const char *input, size_t length, int admin, const char *warning) {
    if (accounts_ready() && (!admin || accounts_admin()) && input && length && length < sizeof(pending.input))
        request(Action::Shell, unsigned(length), unsigned(admin), input, warning);
}

extern "C" void process_command(unsigned argc, char **argv) {
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "list"))) {
        show_list();
        return;
    }
    if (argc == 2 && !strcmp(argv[1], "cancel")) {
        task_manager_cancel();
        say("Pending action cancelled.");
        return;
    }
    if (argc < 3) {
        help();
        return;
    }
    const char *op = argv[1], *target = argv[2];
    if (!strcmp(op, "confirm") && argc == 3) {
        confirm(target);
        return;
    }
    if (!strcmp(op, "kill") && argc == 3 && !strcmp(target, "all")) {
        request_all();
        return;
    }
    int service = service_id(target);
    if (service >= 0) {
        auto id = static_cast<Service>(service);
        if (id == Antivirus && argc == 3 && (!strcmp(op, "start") || !strcmp(op, "stop"))) {
            service_call(av_command, "av", !strcmp(op, "start") ? "on" : "off");
            return;
        }
        if (!strcmp(op, "info") && argc == 3)
            service_info(id);
        else if (!strcmp(op, "stop") && argc == 3) {
            if (id < Network) say("Core component is protected.");
            else if (!strcmp(service_state(id), "unavailable")) say("Service unavailable on this architecture or hardware.");
            else request(Action::StopService, unsigned(id));
        } else if (!strcmp(op, "start")) {
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
            if (id == Network && argc == 4 && !strcmp(argv[3], "experimental")) {
                request(Action::ExperimentalNetwork);
                return;
            }
#endif
            if (id == Antivirus) say("av on|off [all|ramfs|initfs|exec]");
            else service_start(id, argc - 3, argv + 3);
        }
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
                if (task.state == LX_EXITED) result(lx_restart(pid), "Started process PID ");
                else request(Action::Restart, pid);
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
                if (action == LX_TASK_KILL && task.state != LX_EXITED) request(Action::Kill, pid);
                else if (action == LX_TASK_PAUSE && task.state == LX_READY) request(Action::Pause, pid);
                else if (action == LX_TASK_LIMIT && value <= 3600 && task.state != LX_EXITED &&
                         (value ? !task.limit || value < task.limit : task.limit != 0)) request(Action::Limit, pid, value);
                else report_control(pid, action, value);
            }
            return;
        }
    }
    say("Unknown process or system component.");
}

extern "C" int task_manager_active() { return active_view != View::None; }
extern "C" void task_manager_cancel() { secure_erase(&pending, sizeof(pending)); }
extern "C" void task_manager_input_activity() { watching = false; }

extern "C" void task_manager_session_end() {
    active_view = View::None;
    order = Order::Pid;
    watching = sampling = cpu_known = false;
    for (auto &sample : samples) sample = {};
    task_manager_cancel();
}

extern "C" int task_manager_refresh() {
    if (!watching || !task_manager_active() || timer_ticks() - last_draw < 100) return 0;
    render(active_view, true);
    return 1;
}

extern "C" void task_manager_command(unsigned argc, char **argv) {
    if (!accounts_admin()) return;
    const char *op = argc > 1 ? argv[1] : "";
    if (argc == 3 && !strcmp(op, "sort")) {
        if (!strcmp(argv[2], "pid")) order = Order::Pid;
        else if (!strcmp(argv[2], "cpu")) order = Order::Cpu;
        else if (!strcmp(argv[2], "memory")) order = Order::Memory;
        else { say("usage: sort pid|cpu|memory"); return; }
        if (task_manager_active()) active_view = View::Tasks;
        render(View::Tasks, task_manager_active());
        return;
    }
    if (argc == 1) {
        active_view = View::Overview;
        render(active_view, true);
        return;
    }
    if (argc == 2) {
        if (!strcmp(op, "help")) {
            say("Tabs: overview | processes | services | performance");
            say("Inside Task Manager: 1..4, r, watch, q");
            say("Process sorting: sort pid|cpu|memory");
            say("Task Manager power actions: reboot | shutdown");
            help();
            return;
        }
        View view = View::None;
        if (!strcmp(op, "overview") || !strcmp(op, "1")) view = View::Overview;
        else if (!strcmp(op, "processes") || !strcmp(op, "2")) view = View::Tasks;
        else if (!strcmp(op, "services") || !strcmp(op, "3")) view = View::Services;
        else if (!strcmp(op, "performance") || !strcmp(op, "4")) view = View::Performance;
        if (view != View::None) {
            if (task_manager_active()) active_view = view;
            render(view, task_manager_active());
            return;
        }
        if (!strcmp(op, "r") || !strcmp(op, "watch")) {
            watching = !strcmp(op, "watch");
            if (!task_manager_active()) active_view = View::Overview;
            render(active_view, true);
            return;
        }
        if (!strcmp(op, "q") || !strcmp(op, "exit")) {
            task_manager_session_end();
            return;
        }
        if (!strcmp(op, "shutdown")) { request(Action::Halt); return; }
        if (!strcmp(op, "reboot")) {
#ifdef MAGNUS_ARM64
            say("The ARM64 port has no reset driver.");
#else
            request(Action::Reboot);
#endif
            return;
        }
    }
    process_command(argc, argv);
}

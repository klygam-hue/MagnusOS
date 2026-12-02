#include "i18n.h"
#include "kernel.h"
#include "shell_info.h"

namespace {
struct CommandHelp {
    const char *name, *usage, *en, *ru;
};
constexpr CommandHelp commands[] = {
#define SHELL_COMMAND(id, name, usage, en, ru) {name, usage, en, ru},
#include "shell_commands.def"
#undef SHELL_COMMAND
};
constexpr unsigned command_count = sizeof(commands) / sizeof(commands[0]);
constexpr unsigned page_size = 12;
constexpr unsigned page_count = (command_count + page_size - 1) / page_size;
static_assert(command_count == unsigned(ShellCommand::Unknown) && page_count <= 9);

struct SubcommandHelp {
    ShellCommand command;
    const char *name, *alias, *args, *en, *ru;
};
#define SUB(command, name, args, en, ru) {ShellCommand::command, name, nullptr, args, en, ru}
#define ALIAS(command, name, alias, args, en, ru) {ShellCommand::command, name, alias, args, en, ru}
constexpr SubcommandHelp subcommands[] = {
    SUB(Users, "list", "", "Lists local accounts and their roles.", "Показывает локальные записи и их роли."),
    SUB(Users, "add", "<name> [user|admin]", "Adds a RAM account after password confirmation.", "Создаёт запись в RAM после подтверждения пароля."),
    SUB(Users, "reset", "<name>", "Replaces another account's password after administrator verification.", "Заменяет пароль другой записи после проверки администратора."),
    SUB(Users, "remove", "<name>", "Deletes another local account and its RAM files.", "Удаляет другую учётную запись и её файлы в RAM."),
    SUB(Check, "updates", "[IPv4|serial]", "Checks the release catalog for MagnusOS and installed programs.",
        "Сверяет с каталогом версии MagnusOS и установленных программ."),
    SUB(Antivirus, "status", "", "Shows active checks and counters.", "Показывает активные проверки и счётчики."),
    SUB(Antivirus, "scan", "[file]", "Scans one file or all RAMFS and initfs files.", "Проверяет один файл или все файлы RAMFS и initfs."),
    SUB(Antivirus, "log", "", "Lists the last 16 rejected checks.", "Показывает до 16 последних отказов проверки."),
    SUB(Antivirus, "test", "", "Checks detection with a harmless in-memory sample.", "Проверяет обнаружение на безопасном образце в памяти."),
    SUB(Lang, "list", "", "Lists available languages.", "Показывает доступные языки."),
    SUB(Lang, "ru", "", "Switches output to Russian.", "Переключает вывод на русский."),
    SUB(Lang, "en", "", "Switches output to English.", "Переключает вывод на английский."),
    SUB(Settings, "help", "", "Shows settings syntax.", "Показывает синтаксис настроек."),
    SUB(Settings, "show", "", "Prints the current profile.", "Выводит текущий профиль."),
    SUB(Settings, "themes", "", "Lists available themes.", "Перечисляет доступные темы."),
    SUB(Settings, "theme", "<name>", "Applies a theme and replaces its palette.",
        "Применяет тему и заменяет палитру."),
    SUB(Settings, "set", "<key> <value>", "Changes one setting.", "Меняет один параметр оформления."),
    SUB(Settings, "palette", "<0..15> <RRGGBB>", "Replaces one RGB palette entry.",
        "Заменяет один RGB-цвет палитры."),
    SUB(Settings, "save", "<file>", "Writes the profile to a RAM file.",
        "Записывает профиль в RAM-файл."),
    SUB(Settings, "load", "<file>", "Validates and applies a RAM profile.",
        "Проверяет и применяет профиль из RAM."),
    SUB(Settings, "reset", "", "Restores factory settings for this session.",
        "Возвращает заводские настройки на сеанс."),
    ALIAS(Net, "status", "stats", "", "Shows link, IPv4, DHCP and packet counters.",
          "Показывает связь, IPv4, DHCP и счётчики пакетов."),
    SUB(Net, "up", "[experimental]", "Enables Ethernet. RTL8168 requires experimental.",
        "Включает Ethernet. RTL8168 требует experimental."),
    SUB(Net, "down", "", "Stops Ethernet and clears its IP configuration.",
        "Отключает Ethernet и сбрасывает его IP-настройки."),
    SUB(Net, "set", "<ip> <mask> <gateway> <dns>", "Sets static IPv4. DNS is stored only.",
        "Задаёт статический IPv4. Адрес DNS только хранится."),
    SUB(Net, "dhcp", "", "Requests an IPv4 lease from the DHCP server.",
        "Запрашивает IPv4 у сервера DHCP."),
    SUB(Net, "ping", "<ip>", "Queues an ICMP echo. See net stats for replies.",
        "Ставит ICMP-пакет в очередь. Ответы видны в net stats."),
    SUB(Net, "help", "", "Shows Ethernet command syntax.", "Показывает синтаксис сетевых команд."),
    SUB(Router, "status", "", "Shows the local gateway and link state.",
        "Показывает локальный шлюз и состояние связи."),
    ALIAS(Router, "devices", "neighbors", "", "Shows recently observed ARP neighbors.",
          "Показывает недавно замеченных ARP-соседей."),
    SUB(Router, "scan", "", "Starts ARP discovery on the configured private subnet.",
        "Запускает ARP-поиск в настроенной частной подсети."),
    SUB(Router, "stop", "", "Stops discovery and keeps the observations.",
        "Останавливает поиск и сохраняет наблюдения."),
    SUB(Router, "forget", "", "Stops discovery and clears observations.",
        "Останавливает поиск и удаляет наблюдения."),
    SUB(Router, "ping", "", "Queues an ICMP echo to the local gateway.",
        "Ставит ICMP-пакет к локальному шлюзу в очередь."),
    SUB(Router, "gateway", "[<ip>]", "Shows or changes the gateway on this OS.",
        "Показывает или меняет адрес шлюза в этой ОС."),
    SUB(Router, "help", "", "Shows local router diagnostics.",
        "Показывает команды локальной диагностики."),
    SUB(Modem, "status", "", "Shows whether the serial modem is attached.",
        "Показывает, подключён ли последовательный модем."),
    SUB(Modem, "attach", "com2", "Enables AT and GNSS reception on COM2.",
        "Включает приём AT и GNSS через COM2."),
    SUB(Modem, "detach", "", "Stops listening and clears the GNSS fix.",
        "Прекращает приём и стирает координаты GNSS."),
    SUB(Modem, "query", "<sim|signal|registration>", "Asks for SIM, signal or registration status.",
        "Запрашивает состояние SIM, сигнала или регистрации."),
    SUB(Modem, "help", "", "Shows serial modem syntax.", "Показывает синтаксис команд модема."),
    SUB(Location, "clear", "", "Forgets the last stored position.", "Удаляет сохранённые координаты."),
    SUB(Location, "feed", "<RMC>", "Parses a test NMEA RMC sentence.",
        "Разбирает тестовую строку NMEA RMC."),
    ALIAS(Audio, "status", "devices", "", "Shows output, playback and controller status.",
          "Показывает выход, воспроизведение и контроллеры."),
    SUB(Audio, "use", "<off|speaker|ac97>", "Switches output or disables it.",
        "Меняет аудиовыход или отключает его."),
    SUB(Audio, "volume", "<0..100>", "Sets the output level.", "Задаёт громкость."),
    SUB(Audio, "mute", "<on|off>", "Toggles mute without changing the volume setting.",
        "Включает или снимает заглушение, сохраняя громкость."),
    SUB(Audio, "tone", "<Hz> <ms>", "Plays a 20..12000 Hz tone for 1..5000 ms.",
        "Играет тон 20..12000 Гц длительностью 1..5000 мс."),
    SUB(Audio, "play", "<file.wav>", "Plays PCM WAV from RAM through AC'97.",
        "Воспроизводит PCM WAV из RAM через AC'97."),
    SUB(Audio, "stop", "", "Stops playback and keeps the selected output.",
        "Останавливает звук и сохраняет выбор выхода."),
    SUB(Audio, "help", "", "Shows audio command syntax.", "Показывает синтаксис аудиокоманд."),
    SUB(Devices, "list", "[all|net|audio|display|storage|usb|bridge] [page]",
        "Lists PCI devices by class and page.", "Показывает PCI-устройства по классу и странице."),
    SUB(Devices, "show", "<bb:ss.f>", "Shows details for a hexadecimal PCI address.",
        "Показывает детали по шестнадцатеричному адресу PCI."),
    SUB(Devices, "drivers", "", "Shows network and audio driver status.",
        "Показывает состояние сетевого и звукового драйверов."),
    SUB(Devices, "refresh", "", "Reads PCI inventory again.", "Заново считывает список устройств PCI."),
    SUB(Devices, "net", "[<operation>]", "Passes the operation to net. See info net.",
        "Передаёт команду в net. См. info net."),
    SUB(Devices, "router", "[<operation>]", "Passes the operation to router. See info router.",
        "Передаёт команду в router. См. info router."),
    SUB(Devices, "help", "", "Shows device manager syntax.",
        "Показывает синтаксис диспетчера устройств."),
    SUB(Linux, "help", "", "Shows Linux compatibility commands.",
        "Показывает команды слоя совместимости Linux."),
    SUB(Linux, "status", "", "Shows available ELF execution and graphics support.",
        "Показывает доступность запуска ELF и графики."),
    SUB(Linux, "files", "", "Lists files embedded in the read-only initfs.",
        "Показывает встроенные файлы из initfs."),
    SUB(Linux, "inspect", "<path>", "Checks an ELF file without executing it.",
        "Проверяет ELF без запуска."),
    SUB(Linux, "run", "<path> [<args> ...]", "Runs an ELF in the foreground. Ctrl+C ends it.",
        "Запускает ELF на переднем плане. Ctrl+C завершает его."),
    SUB(Linux, "limit", "[<0..3600>]", "Shows or sets the default CPU limit. 0 disables it.",
        "Показывает или задаёт лимит CPU новых задач. 0 отключает."),
    SUB(Process, "list", "", "Lists processes and system components.",
        "Показывает процессы и системные компоненты."),
    SUB(Process, "info", "<PID|service>", "Shows process usage or service details.",
        "Показывает ресурсы процесса или детали службы."),
    SUB(Process, "log", "<PID>", "Prints the last 1024 bytes of process output.",
        "Показывает последние 1024 байта вывода процесса."),
    SUB(Process, "start", "<path|service> [<args> ...]",
        "Starts an ELF in the background or starts a service.",
        "Запускает ELF в фоне или включает службу."),
    SUB(Process, "stop", "<PID|service>", "Terminates a task or stops a service.",
        "Завершает задачу или выключает службу."),
    SUB(Process, "pause", "<PID>", "Pauses a task and keeps its memory.",
        "Приостанавливает процесс и сохраняет его память."),
    SUB(Process, "resume", "<PID>", "Returns a paused task to the run queue.",
        "Возвращает приостановленный процесс в очередь."),
    SUB(Process, "kill", "<PID>", "Forces a task to exit and releases its memory.",
        "Принудительно завершает процесс и освобождает память."),
    SUB(Process, "restart", "<PID>", "Starts the same program and arguments under a new PID.",
        "Запускает ту же программу с аргументами под новым PID."),
    SUB(Process, "fg", "<PID>", "Gives a ready task the terminal. Ctrl+C ends it.",
        "Передаёт терминал готовому процессу. Ctrl+C завершает его."),
    SUB(Process, "priority", "<PID> <1..4>", "Sets the length of the task's CPU slice.",
        "Задаёт длину кванта CPU процесса."),
    SUB(Process, "limit", "<PID> <0..3600>", "Sets this task's CPU time limit. 0 disables it.",
        "Задаёт лимит CPU этого процесса. 0 отключает."),
    SUB(Process, "help", "", "Shows process and service syntax.",
        "Показывает синтаксис управления задачами и службами."),
    SUB(Fault, "null", "", "Tests protection of address zero.", "Проверяет защиту нулевого адреса."),
    SUB(Fault, "ro", "", "Tests write protection of kernel code.",
        "Проверяет защиту кода ядра от записи."),
    SUB(Fault, "stack", "", "Tests the guard page below the kernel stack.",
        "Проверяет защитную страницу стека ядра."),
    SUB(Fault, "nx", "", "Tests the ban on execution from the heap.",
        "Проверяет запрет исполнения кода из кучи."),
};
#undef ALIAS
#undef SUB

const char *localized(const char *en, const char *ru) { return i18n_language()[0] == 'r' ? ru : en; }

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
        print_line(localized(commands[i].en, commands[i].ru));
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

void notes(ShellCommand command) {
    using C = ShellCommand;
    switch (command) {
    case C::Fault:
        console_message("This test stops the system. Unsaved RAM data will be lost.\n");
        break;
    case C::Reboot:
        console_message("The ARM64 port has no reset driver.\n");
        break;
    case C::Shutdown:
        console_message("The machine remains powered. RAM files are volatile.\n");
        break;
    case C::Net:
    case C::Router:
    case C::Modem:
    case C::Location:
    case C::Audio:
        console_message("This driver is unavailable on ARM64.\n");
        break;
    case C::Devices:
        console_message("On ARM64, this command reports the boot hardware summary.\n");
        break;
    case C::Linux:
    case C::Process:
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
        console_message("language: ru/en | prompt: text | palette0..15: RRGGBB\n");
    } else if (sub.command == ShellCommand::Process && !strcmp(sub.name, "start")) {
        print_line("proc start network [experimental] | router | modem com2");
        print_line("proc start audio tone <Hz> <ms> | audio play <file.wav>");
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
            if (sub.command != canonical(command))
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
            print_line(localized(sub.en, sub.ru));
            subcommand_notes(sub);
            notes(command);
            return;
        }
        console_message("Unknown subcommand. Use info with just the command name.\n");
        return;
    }
    print_line(item.usage);
    print_line(localized(item.en, item.ru));
    for (const auto &sub : subcommands) {
        if (sub.command != canonical(command))
            continue;
        console_write(sub.name);
        if (sub.alias) {
            console_write("/");
            console_write(sub.alias);
        }
        console_write(" - ");
        print_line(localized(sub.en, sub.ru));
    }
    notes(command);
}

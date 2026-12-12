#include "i18n.h"
#include "platform.h"
#include "kernel.h"
#include "surface.h"
#include "net.h"
#include "location.h"
#include "radio.h"
#include "graphics.h"
#include "audio.h"
#include "devices.h"
#include "linux_compat.h"
#include "settings.h"
#include "process_manager.h"
#include "antivirus.h"
#include "updates.h"
#include "shell_info.h"
#include "accounts.h"
#include "sha256.h"
namespace {
constexpr size_t file_count = 32, user_files = 16, file_capacity = 2048;
struct File { unsigned owner; char name[32]; char data[file_capacity]; size_t size; };
File *files[file_count];
bool home_initialized[ACCOUNT_MAX];
char line[256]; size_t length;
bool last_cr, overflow;
void prompt() {
    console_color(settings_accent_color());
    if (av_enabled() != AV_ALL) {
        console_color(0x0e);
        console_write(av_enabled() ? "[AV partial] " : "[AV OFF] ");
        console_color(settings_accent_color());
    }
    console_write(task_manager_active() ? "tasks> " : settings_get()->prompt);
    console_color(settings_text_color());
}
void println(const char *text) { console_write(text); console_putc('\n'); }
void message(const char *text) { console_message(text); console_putc('\n'); }
void number(uint64_t value) { console_uint(value, 10); }
File *find(const char *name) {
    unsigned owner = accounts_id();
    if (!owner) return nullptr;
    for (auto *file : files) if (file && file->owner == owner && strcmp(file->name, name) == 0) return file;
    return nullptr;
}
void erase(File *&slot) {
    secure_erase(slot, sizeof(*slot));
    page_free(slot);
    slot = nullptr;
}
bool valid_name(const char *name) {
    size_t n = strlen(name);
    if (!n || n > 31 || !strcmp(name, ".") || !strcmp(name, "..")) return false;
    for (size_t i = 0; i < n; ++i) {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return false;
    }
    return true;
}
File *create(const char *name) {
    unsigned owner = accounts_id();
    if (!owner) return nullptr;
    if (!valid_name(name)) { message("error: filename must use 1..31 letters, digits, '.', '_' or '-'"); return nullptr; }
    if (auto *file = find(name)) return file;
    unsigned used = 0;
    File **free = nullptr;
    for (auto &file : files) {
        if (file && file->owner == owner) ++used;
        if (!file && !free) free = &file;
    }
    if (!free || used >= user_files) { message("error: RAM filesystem is full"); return nullptr; }
    auto *file = static_cast<File *>(page_alloc());
    if (!file) { message("error: RAM filesystem is full"); return nullptr; }
    *file = {};
    file->owner = owner;
    memcpy(file->name, name, strlen(name) + 1);
    *free = file;
    return file;
}
void signed_number(int64_t value) {
    if (value < 0) { console_putc('-'); number(uint64_t(-(value + 1)) + 1); }
    else number(static_cast<uint64_t>(value));
}
bool expect(const Command &cmd, unsigned n, const char *usage) {
    if (cmd.argc == n) return true;
    console_message("usage: "); message(usage); return false;
}
void selftest() {
    bool ok = memory_selftest() != 0;
    uint32_t pixels[16]={}; Surface surface{}; Damage damage{};
    ok &= graphics_create_surface(GFX_SOFTWARE,&surface,pixels,sizeof(pixels),4,4,4) != 0;
    ok &= !graphics_available(GFX_VULKAN) && !graphics_available(GFX_DIRECT3D12);
    surface_fill(&surface,-1,-1,3,3,0x123456);
    ok &= pixels[0]==0x123456 && pixels[2]==0 && surface_damage(&surface,&damage);
    ok &= damage.width==2 && damage.height==2;
    char input[] = "echo \"hello world\""; Command parsed{};
    ok &= magnus_parse(input, sizeof(input)-1, &parsed) == 0 && parsed.argc == 2;
    ok &= strcmp(input + parsed.offsets[1], "hello world") == 0;
    int64_t value = 0;
    ok &= magnus_calculate("-42", "*", "2", &value) == 0 && value == -84;
    ok &= magnus_calculate("1", "/", "0", &value) == 2;
    ok &= magnus_calculate("9223372036854775807", "+", "1", &value) == 4;
    const uint8_t data[] = {'h','e','l','l','o'};
    ok &= magnus_checksum(data, 5) == 0xa430d84680aabd0bull;
    message(ok ? "SELFTEST PASS: pages, heap, Rust parser, arithmetic, checksum" : "SELFTEST FAIL");
}
bool allowed(ShellCommand command) {
    if (accounts_admin()) return true;
    switch (command) {
    case ShellCommand::Net: case ShellCommand::Devices: case ShellCommand::Router:
    case ShellCommand::Modem: case ShellCommand::Bluetooth: case ShellCommand::Location: case ShellCommand::Linux:
    case ShellCommand::Process: case ShellCommand::Ps: case ShellCommand::TaskManager: case ShellCommand::Users:
    case ShellCommand::Audio: case ShellCommand::Antivirus: case ShellCommand::Check:
    case ShellCommand::Kernel: case ShellCommand::Fault: case ShellCommand::Reboot: case ShellCommand::Shutdown:
        return false;
    default: return true;
    }
}
void kernel_command(unsigned argc, char **args) {
    const char *op = argc > 1 ? args[1] : "status";
    if (argc <= 2 && !strcmp(op, "status")) {
        platform_version(); platform_cpu(); platform_uptime(); platform_memory();
        accounts_identity(); accounts_autolock(nullptr);
        char *av[] = {const_cast<char *>("av")};
        av_command(1, av);
    } else if (argc == 2 && !strcmp(op, "check")) {
        selftest();
        char *av[] = {const_cast<char *>("av"), const_cast<char *>("test")};
        av_command(2, av);
    } else if (argc >= 2 && !strcmp(op, "av")) {
        av_command(argc - 1, args + 1);
    } else if (argc == 2 && !strcmp(op, "devices")) {
        char *list[] = {args[1], const_cast<char *>("list")};
        devices_command(2, list);
    } else if (argc == 2 && !strcmp(op, "help")) {
        println("kernel status | check | devices | services | processes | performance");
        println("kernel info <id> | start <target> [args] | stop <target> | av [args]");
        println("kernel reboot | shutdown | info kernel");
        println("kernel pause | resume | kill | restart | fg | log | priority | limit");
    } else {
        task_manager_command(argc, args);
    }
}

const char *risk(ShellCommand c, unsigned n, char **args) {
    using C = ShellCommand;
    const char *op = n > 1 ? args[1] : "";
    if (c == C::Fault) return "This test stops the system. Unsaved RAM data will be lost.\n";
    if (c == C::Remove && n == 2 && find(op)) return "Warning: this RAM file will be deleted permanently.";
    if (c == C::Settings && n == 3 && !strcmp(op, "save") && find(args[2]))
        return "Warning: this will overwrite an existing RAM file.";
    if (c == C::Settings && n == 2 && !strcmp(op, "reset"))
        return "Warning: current terminal settings will be reset.";
    if (c == C::Autolock && n == 2 && *op) {
        while (*op == '0') ++op;
        if (!*op) return "Warning: automatic locking will be disabled.";
    }
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
    // Device Manager forwards nested commands to the same drivers.
    if (c == C::Devices && (!strcmp(op, "net") || !strcmp(op, "router")))
        return risk(!strcmp(op, "net") ? C::Net : C::Router, n-1, args+1);
    if (c == C::Router && n == 3 && !strcmp(op, "gateway"))
        return "Warning: changing the network may disconnect you.";
    if (c == C::Router && n == 2 && !strcmp(op, "forget"))
        return "Warning: the LAN observation list will be erased.";
    if (c == C::Linux && n == 3 && !strcmp(op, "limit") && *args[2]) {
        const char *value = args[2];
        while (*value == '0') ++value;
        if (!*value) return "Warning: new processes will have no CPU time limit.";
    }
    if (c == C::Net && n == 3 && !strcmp(op, "up") && !strcmp(args[2], "experimental"))
        return "Warning: the experimental network driver can make the system unstable.";
    if (c == C::Net && (!strcmp(op, "down") || !strcmp(op, "set") || !strcmp(op, "dhcp")))
        return "Warning: changing the network may disconnect you.";
    if (c == C::Modem && (!strcmp(op, "apn") || !strcmp(op, "data") || !strcmp(op, "detach")))
        return "Warning: modem changes may disconnect you or incur charges.";
    if (c == C::Bluetooth && !strcmp(op, "detach"))
        return "Disconnecting Bluetooth clears the discovery list.";
#endif
    return nullptr;
}

void execute(const char *input, size_t size, bool confirmed = false) {
    char parsed[256];
    if (size >= sizeof(parsed)) return;
    memcpy(parsed, input, size + 1);
    Command cmd{}; int error = magnus_parse(parsed, size, &cmd);
    if (error) {
        message(error == 1 ? "error: unclosed quote" : error == 2 ? "error: too many arguments (max 12)" : "error: invalid escape or input"); return;
    }
    if (!cmd.argc) return;
    char *args[13];
    if (!confirmed && task_manager_active()) {
        args[0] = const_cast<char *>("taskmgr");
        for (unsigned i = 0; i < cmd.argc; ++i) args[i + 1] = parsed + cmd.offsets[i];
        if (!strcmp(args[1], "taskmgr") || !strcmp(args[1], "proc"))
            task_manager_command(cmd.argc, args + 1);
        else task_manager_command(cmd.argc + 1, args);
        return;
    }
    for (unsigned i = 0; i < cmd.argc; ++i) args[i] = parsed + cmd.offsets[i];
    const char *name = args[0];
    const auto command = shell_command_lookup(name);
    if (!allowed(command)) {
        console_write("Administrator access required.\n");
        return;
    }
    if (command == ShellCommand::Confirm || command == ShellCommand::Cancel) {
        if (!expect(cmd, command == ShellCommand::Confirm ? 2 : 1, "confirm <number> | cancel")) return;
        char *control[] = {const_cast<char *>("proc"), args[0], cmd.argc == 2 ? args[1] : nullptr};
        process_command(cmd.argc + 1, control);
        return;
    }
    if (command == ShellCommand::Fault) {
#ifdef MAGNUS_SERIAL_PORT
        message("Fault probes require a protected MMU port.");
        return;
#else
        if (cmd.argc > 2 || (cmd.argc == 2 && strcmp(args[1],"null") && strcmp(args[1],"ro") &&
            strcmp(args[1],"stack") && strcmp(args[1],"nx"))) {
            println("fault [null|ro|stack|nx]"); return;
        }
#endif
    }
    if (!confirmed) {
        if (const char *warning = risk(command, cmd.argc, args)) {
            process_request_shell(input, size, accounts_admin(), warning);
            return;
        }
    }
    if (command == ShellCommand::Kernel) kernel_command(cmd.argc, args);
    else if (command == ShellCommand::Info) shell_info_command(cmd.argc,args);
    else if (command == ShellCommand::Help) {
        message("info <command> [<subcommand>]");
        println("kernel help | av on|off [all|ramfs|initfs|exec] | confirm <number> | cancel");
        message("help version clear echo cpu uptime mem selftest");
        message("ls cat <file> touch <file> write <file> <text> rm <file>");
        message("calc <integer> <+|-|*|/|%> <integer> | hash <text>");
        message("color <0..15> | reboot | shutdown | fault");
        message("net help | modem status | location | gfx | audio help");
        message("devices help | router help | lang en|list");
        message("linux help | linux files | linux run /bin/hello");
        message("settings help | settings themes | settings show");
        message("taskmgr | ps | proc help");
        message("av status | av scan [file] | av log | av test");
        message("check updates [IPv4|serial]");
        println("whoami | users list | passwd | lock | logout | autolock [minutes]");
        message("Quotes and backslash escapes supported; files live in RAM.");
    } else if (command == ShellCommand::Whoami) { if (expect(cmd, 1, "whoami")) accounts_identity(); }
    else if (command == ShellCommand::Users) accounts_command(cmd.argc, args);
    else if (command == ShellCommand::Password) { if (expect(cmd, 1, "passwd")) accounts_password(); }
    else if (command == ShellCommand::Lock) { if (expect(cmd, 1, "lock")) accounts_lock(); }
    else if (command == ShellCommand::Logout) { if (expect(cmd, 1, "logout")) accounts_logout(); }
    else if (command == ShellCommand::Autolock) {
        if (cmd.argc <= 2) accounts_autolock(cmd.argc > 1 ? args[1] : nullptr);
        else message("usage: autolock [0..120]");
    }
    else if (command == ShellCommand::Lang||command == ShellCommand::Language) i18n_command(cmd.argc,args);
    else if (command == ShellCommand::Net) network_command(cmd.argc,args);
    else if (command == ShellCommand::Devices) devices_command(cmd.argc,args);
    else if (command == ShellCommand::Router) router_command(cmd.argc,args);
    else if (command == ShellCommand::Modem) mobile_command(cmd.argc,args);
    else if (command == ShellCommand::Bluetooth) bluetooth_command(cmd.argc,args);
    else if (command == ShellCommand::Location) location_command(cmd.argc,args);
    else if (command == ShellCommand::Graphics) graphics_command();
    else if (command == ShellCommand::Linux) linux_command(cmd.argc,args);
    else if (command == ShellCommand::Antivirus) av_command(cmd.argc,args);
    else if (command == ShellCommand::Check) updates_command(cmd.argc,args);
    else if (command == ShellCommand::Process || command == ShellCommand::Ps) process_command(cmd.argc,args);
    else if (command == ShellCommand::TaskManager) task_manager_command(cmd.argc,args);
    else if (command == ShellCommand::Settings) settings_command(cmd.argc,args);
    else if (command == ShellCommand::Audio) {
        if(cmd.argc==3&&!strcmp(args[1],"play")){
            File *file=find(args[2]);
            if(!file)message("error: file not found");
            else if(!audio_play_wav(file->data,file->size))message("error: audio playback unavailable; check device, driver and PCM WAV format");
            else message("WAV playback started");
        }else audio_command(cmd.argc,args);
    }
    else if (command == ShellCommand::Version) platform_version();
    else if (command == ShellCommand::Clear) console_clear();
    else if (command == ShellCommand::Echo) {
        for (unsigned i=1;i<cmd.argc;++i) { if (i>1) console_putc(' '); console_write(args[i]); } console_putc('\n');
    } else if (command == ShellCommand::Cpu) platform_cpu();
    else if (command == ShellCommand::Uptime) platform_uptime();
    else if (command == ShellCommand::Memory) { platform_memory();
    } else if (command == ShellCommand::Selftest) selftest();
    else if (command == ShellCommand::List) {
        for (auto *file : files) if (file && file->owner == accounts_id()) { console_write(file->name); console_message("  "); number(file->size); message(" bytes"); }
    } else if (command == ShellCommand::Touch) { if (expect(cmd,2,"touch <file>")) create(args[1]); }
    else if (command == ShellCommand::Read) {
        if (expect(cmd,2,"cat <file>")) {
            if (auto *file = find(args[1])) {
                bool text=true;for(size_t i=0;i<file->size;++i){unsigned char c=static_cast<unsigned char>(file->data[i]);if(c!='\n'&&c!='\t'&&(c<32||c>=127)){text=false;break;}}
                if(text)println(file->data);else message("Binary file; use audio play for PCM WAV");
            }else message("error: file not found");
        }
    } else if (command == ShellCommand::Remove) {
        if (expect(cmd,2,"rm <file>")) {
            auto *file = find(args[1]);
            if (!file) message("error: file not found");
            else for (auto &slot : files) if (slot == file) { erase(slot); break; }
        }
    } else if (command == ShellCommand::Write) {
        if (cmd.argc < 3) { message("usage: write <file> <text>"); return; }
        size_t bytes = 0;
        for (unsigned i=2;i<cmd.argc;++i) bytes += strlen(args[i]) + (i>2 ? 1 : 0);
        if (bytes >= file_capacity) { message("error: file too large"); return; }
        char payload[file_capacity];
        size_t pos = 0;
        for (unsigned i = 2; i < cmd.argc; ++i) {
            if (i > 2) payload[pos++] = ' ';
            size_t n = strlen(args[i]);
            memcpy(payload + pos, args[i], n);
            pos += n;
        }
        if (!confirmed && find(args[1])) {
            if ((av_enabled() & AV_RAMFS) && av_scan(args[1], payload, pos, nullptr).verdict != AV_NO_MATCH) {
                message("Antivirus blocked the write. See av log.");
                return;
            }
            process_request_shell(input, size, 0, "Warning: this will overwrite an existing RAM file.");
            return;
        }
        if (shell_store_file(args[1], payload, pos)) message("written");
    } else if (command == ShellCommand::Calc) {
        if (!expect(cmd,4,"calc <integer> <+|-|*|/|%> <integer>")) return;
        int64_t value; int status=magnus_calculate(args[1],args[2],args[3],&value);
        if (!status) { signed_number(value); console_putc('\n'); }
        else message(status==1 ? "error: invalid signed 64-bit integer" : status==2 ? "error: division by zero" : status==4 ? "error: integer overflow" : "error: unknown operator");
    } else if (command == ShellCommand::Hash) {
        if (expect(cmd,2,"hash <text>")) { console_message("FNV1a64: 0x"); console_uint(magnus_checksum(reinterpret_cast<uint8_t *>(args[1]),strlen(args[1])),16); console_putc('\n'); }
    } else if (command == ShellCommand::Color) {
        if (!expect(cmd,2,"color <0..15>")) return;
        unsigned value=0; size_t n=strlen(args[1]); bool valid=n>0 && n<=2;
        for(size_t i=0;i<n;++i) { valid &= args[1][i]>='0' && args[1][i]<='9'; value=value*10+unsigned(args[1][i]-'0'); }
        if(valid && value<=15) { settings_set("foreground",args[1]); console_color(settings_text_color()); } else message("error: color must be 0..15");
    } else if (command == ShellCommand::Reboot || command == ShellCommand::Shutdown) {
        if (cmd.argc != 1) { println("reboot | shutdown"); return; }
        char *power[] = {const_cast<char *>("taskmgr"), args[0]};
        task_manager_command(2, power);
    } else if (command == ShellCommand::Fault) {
        platform_fault(cmd.argc,args);
    }
    else { console_message("error: unknown command: "); println(name); }
}
}
extern "C" void shell_confirmed(char *input, size_t size) { execute(input, size, true); }
extern "C" void shell_init() { accounts_start(); }
extern "C" void shell_account_open() {
    unsigned index = accounts_id() - 1;
    if (!home_initialized[index]) {
        home_initialized[index] = true;
        File *readme = create("readme.txt");
        const char *text = "Welcome to MagnusOS! Type help to list commands.\nRAM files disappear on shutdown.";
        if (readme) {memcpy(readme->data,text,strlen(text)+1);readme->size=strlen(text);}
        if (File *beep=create("beep.wav"))beep->size=audio_demo_wav(beep->data,sizeof(beep->data));
    }
    if(settings_get()->welcome) platform_welcome();
    shell_resume_prompt();
}
extern "C" void shell_input(char c) {
    if (!accounts_ready()) return;
    if (c == '\n' && last_cr) { last_cr=false; return; }
    if (task_manager_active()) task_manager_input_activity();
    last_cr = c == '\r';
    if (c == '\r' || c == '\n') {
        console_putc('\n'); line[length]=0;
        if (overflow) message("error: line too long; command discarded"); else execute(line, length);
        length=0; overflow=false;
        accounts_poll();
        if (accounts_ready()) prompt();
    } else if (c == '\b' || c == 127) { if(length) { --length; console_putc('\b'); } }
    else if (c == 3) { length=0; overflow=false; task_manager_cancel(); message("^C"); prompt(); }
    else if (c >= 32 && c < 127) {
        if (length < sizeof(line)-1 && !overflow) { line[length++]=c; console_putc(c); }
        else overflow=true;
    }
}

extern "C" void shell_poll() {
    if (!length && !overflow && task_manager_refresh()) prompt();
}

extern "C" void shell_resume_prompt() {
    memset(line, 0, sizeof(line));
    length = 0;
    last_cr = overflow = false;
    if (accounts_ready()) prompt();
}

extern "C" unsigned shell_file_capacity() { return file_count; }
extern "C" int shell_file_at(unsigned slot, const char **name, const void **data, size_t *bytes) {
    unsigned owner = accounts_id();
    if (slot >= file_count || !owner || !files[slot] || files[slot]->owner != owner || !name || !data || !bytes) return 0;
    const auto *file = files[slot];
    *name = file->name;
    *data = file->data;
    *bytes = file->size;
    return 1;
}


extern "C" int shell_store_file(const char *name,const void *data,size_t bytes) {
    if(!accounts_id() || !data || bytes>=file_capacity) return 0;
    if ((av_enabled() & AV_RAMFS) && av_scan(name, data, bytes, nullptr).verdict != AV_NO_MATCH) {
        message("Antivirus blocked the write. See av log.");
        return 0;
    }
    File *file=create(name); if(!file) return 0;
    memcpy(file->data,data,bytes); file->data[bytes]=0; file->size=bytes; return 1;
}
extern "C" void shell_account_erase(unsigned id) {
    if (!id || id > ACCOUNT_MAX) return;
    for (auto &file : files) if (file && file->owner == id) erase(file);
    home_initialized[id - 1] = false;
}
extern "C" int shell_read_file(const char *name,const void **data,size_t *bytes) {
    File *file=find(name); if(!file || !data || !bytes) return 0;
    *data=file->data; *bytes=file->size; return 1;
}

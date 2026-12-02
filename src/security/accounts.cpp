#include "accounts.h"
#include "antivirus.h"
#include "audio.h"
#include "kernel.h"
#include "linux_compat.h"
#include "settings.h"
#include "sha256.h"

namespace {
constexpr unsigned no_user = ACCOUNT_MAX, min_password = 15, max_password = 96;
constexpr unsigned default_minutes = 5;
enum Form { Name, Login, Unlock, Old, New, Confirm, Ready };
struct User {
    BootAccount account;
    SystemSettings profile;
    unsigned minutes;
    bool has_profile;
};
User users[ACCOUNT_MAX];
unsigned current = no_user, target = no_user, failures, length;
int source = -1;
uint64_t activity, retry_at, salt_sequence;
bool cr[2], too_long, enrolling, remove_pending;
Form form = Name;
BootAccount pending;
char input[max_password + 1];

const char *local(const char *ru, const char *en) {
    return settings_get()->language[0] == 'r' ? ru : en;
}
void auth_line(const char *text) { console_write(text); console_putc('\n'); }
void clear_input() {
    secure_erase(input, sizeof(input));
    length = 0;
    too_long = false;
}
bool exists(unsigned i) { return i < ACCOUNT_MAX && users[i].account.name[0]; }
unsigned find(const char *name) {
    for (unsigned i = 0; i < ACCOUNT_MAX; ++i)
        if (exists(i) && !strcmp(users[i].account.name, name)) return i;
    return no_user;
}
bool valid_name(const char *name) {
    size_t size = strlen(name);
    if (!size || size > ACCOUNT_NAME_MAX || name[0] < 'a' || name[0] > 'z') return false;
    for (size_t i = 1; i < size; ++i) {
        char c = name[i];
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-' && c != '_') return false;
    }
    return true;
}
void fresh_salt(BootAccount &record) {
    // Соль временной записи уникальна в этом сеансе. Постоянные записи используют CSPRNG машины сборки.
    uint64_t seed[] = {++salt_sequence, timer_ticks(), platform_auth_nonce()};
    uint8_t digest[32];
    sha256_bytes(seed, sizeof(seed), digest);
    memcpy(record.salt, digest, sizeof(record.salt));
    secure_erase(digest, sizeof(digest));
}
bool verify(const BootAccount &record) {
    uint8_t digest[32], diff = 0;
    sha256_password(input, length, record.salt, ACCOUNT_ROUNDS, digest);
    for (unsigned i = 0; i < sizeof(digest); ++i) diff |= digest[i] ^ record.verifier[i];
    secure_erase(digest, sizeof(digest));
    return !diff;
}
void show_prompt() {
    if (retry_at) return;
    switch (form) {
    case Form::Name: console_write(local("Имя пользователя: ", "Username: ")); break;
    case Form::Old: console_write(local("Текущий пароль: ", "Current password: ")); break;
    case Form::New: console_write(local("Новый пароль (15–96 символов): ", "New password (15–96 characters): ")); break;
    case Form::Confirm: console_write(local("Повтори новый пароль: ", "Repeat new password: ")); break;
    case Form::Login: case Form::Unlock: console_write(local("Пароль: ", "Password: ")); break;
    default: break;
    }
}
void screen() {
    console_color(settings_text_color());
    console_secure_clear();
    if (enrolling) {
        auth_line(local("MagnusOS  /  Первый запуск", "MagnusOS  /  First boot"));
        auth_line(local("Задай пароль для admin. Эта запись действует до перезагрузки.",
                   "Set a password for admin. This account lasts until reboot."));
    } else if (form == Unlock) {
        auth_line(local("MagnusOS  /  Экран заблокирован", "MagnusOS  /  Screen locked"));
        auth_line(users[current].account.name);
        auth_line(local("Ctrl+U  Выйти из сеанса", "Ctrl+U  Sign out"));
    } else {
        auth_line(local("MagnusOS  /  Вход", "MagnusOS  /  Sign in"));
    }
    console_putc('\n');
    show_prompt();
}
void select_source(int serial) {
    source = serial;
    console_serial_access(serial != 0);
}
void sign_in(unsigned id) {
    current = id;
    form = Ready;
    failures = 0;
    retry_at = 0;
    activity = timer_ticks();
    if (users[id].has_profile) settings_restore(&users[id].profile);
    console_clear();
    shell_account_open();
}
void delay() {
    if (failures < 6) ++failures;
    unsigned seconds = 1u << (failures - 1);
    retry_at = timer_ticks() + 100 * (seconds > 30 ? 30 : seconds);
    auth_line(local("Вход отклонён. Подожди перед следующей попыткой.", "Authentication failed. Wait before trying again."));
}
void cancel_change() {
    secure_erase(&pending, sizeof(pending));
    target = no_user;
    remove_pending = false;
    form = Ready;
    shell_resume_prompt();
}
void set_account() {
    auto &user = users[target];
    if (!exists(target)) user.minutes = default_minutes;
    user.account = pending;
    secure_erase(&pending, sizeof(pending));
    if (enrolling) {
        enrolling = false;
        sign_in(target);
    } else {
        auth_line(local("Пароль сохранён в RAM.", "Password saved in RAM."));
        cancel_change();
    }
}
void submit() {
    console_putc('\n');
    const Form previous = form;
    switch (previous) {
    case Name:
        if (length) { target = too_long ? no_user : find(input); form = Login; }
        break;
    case Login: case Unlock: case Old: {
        unsigned id = previous == Login ? target : current;
        // Для неизвестного имени используется такая же KDF и то же сообщение об отказе.
        const BootAccount dummy{};
        const bool known = exists(id);
        bool matched = verify(known ? users[id].account : dummy);
        if (!matched || !known || too_long) {
            if (previous == Login) form = Name;
            clear_input();
            delay();
            return;
        }
        failures = 0;
        if (previous == Login) {
            clear_input();
            sign_in(id);
            return;
        }
        if (previous == Unlock) {
            clear_input();
            form = Ready;
            activity = timer_ticks();
            console_clear();
            shell_resume_prompt();
            return;
        }
        if (remove_pending) {
            clear_input();
            shell_account_erase(target + 1);
            secure_erase(&users[target], sizeof(User));
            auth_line(local("Пользователь удалён из RAM.", "Account removed from RAM."));
            cancel_change();
            return;
        }
        form = New;
        break;
    }
    case New:
        if (too_long || length < min_password) {
            auth_line(local("Введи от 15 до 96 печатных символов ASCII.", "Use 15 to 96 printable ASCII characters."));
            break;
        }
        fresh_salt(pending);
        sha256_password(input, length, pending.salt, ACCOUNT_ROUNDS, pending.verifier);
        form = Confirm;
        break;
    case Confirm: {
        bool matched = verify(pending);
        if (matched && !too_long) { clear_input(); set_account(); return; }
        auth_line(local("Пароли не совпали. Введи новый пароль ещё раз.", "Passwords did not match. Enter the new password again."));
        form = New;
        break;
    }
    default: break;
    }
    clear_input();
    show_prompt();
}
}

extern "C" void accounts_start() {
    for (unsigned i = 0; i < boot_account_count && i < ACCOUNT_MAX; ++i) {
        users[i].account = boot_accounts[i];
        users[i].minutes = default_minutes;
    }
    enrolling = !boot_account_count;
    if (enrolling) {
        memcpy(pending.name, "admin", 6);
        pending.admin = 1;
        target = 0;
        form = New;
    }
    screen();
}

extern "C" int accounts_ready() { return form == Ready; }
extern "C" int accounts_locked() { return form == Unlock; }
extern "C" unsigned accounts_id() { return form == Ready ? current + 1 : 0; }
extern "C" int accounts_admin() { return form == Ready && users[current].account.admin; }
extern "C" int accounts_source_allowed(int serial) { return source < 0 || source == serial; }
extern "C" void accounts_input_activity() { activity = timer_ticks(); }
extern "C" int accounts_idle_due() {
    return exists(current) && form != Unlock && users[current].minutes &&
           timer_ticks() - activity >= 6000u * users[current].minutes;
}
extern "C" const char *accounts_name() { return exists(current) ? users[current].account.name : ""; }
extern "C" void accounts_lock() {
    if (form != Ready) return;
    clear_input();
    form = Unlock;
    audio_stop();
    screen();
}

extern "C" void accounts_logout() {
    if (!exists(current)) return;
    users[current].profile = *settings_get();
    users[current].has_profile = true;
    current = target = no_user;
    remove_pending = false;
    form = Name;
    clear_input();
    secure_erase(&pending, sizeof(pending));
    audio_stop();
    lx_session_end();
    av_session_end();
    settings_startup();
    source = -1;
    console_serial_access(1);
    screen();
}

extern "C" void accounts_poll() {
    uint64_t now = timer_ticks();
    if (retry_at && now >= retry_at) {
        retry_at = 0;
        if (!exists(current)) {
            source = -1;
            console_serial_access(1);
            screen();
        } else show_prompt();
    }
    if (accounts_idle_due()) {
        if (form != Ready) {
            secure_erase(&pending, sizeof(pending));
            target = no_user;
            remove_pending = false;
            form = Ready;
            retry_at = 0;
        }
        accounts_lock();
    }
}

extern "C" int accounts_input(int key, int serial) {
    if (serial != 0 && serial != 1) return 1;
#ifdef MAGNUS_HYPERV
    if (serial && key == 29) {
        // Новый веб-сеанс начинает вход с чистого экрана и сохраняет задержку
        // после неверных паролей. Сессия локальной клавиатуры остаётся закрытой для COM1.
        if (source == 0) return 1;
        for (const char *p = "MAGNUS-CONSOLE/1\r\n"; *p; ++p) serial_write_byte(uint8_t(*p));
        if (exists(current)) {
            accounts_logout();
        } else {
            clear_input();
            secure_erase(&pending, sizeof(pending));
            form = enrolling ? New : Name;
            target = enrolling ? 0 : no_user;
            if (enrolling) {
                memcpy(pending.name, "admin", 6);
                pending.admin = 1;
            }
            source = -1;
            console_serial_access(1);
            screen();
        }
        cr[1] = false;
        return 1;
    }
#endif
    if (!accounts_source_allowed(serial)) return 1;
    if (key == '\n' && cr[serial]) { cr[serial] = false; return 1; }
    cr[serial] = key == '\r';
    if (form == Ready) { activity = timer_ticks(); return 0; }
    if (key == 21 && form == Unlock) { accounts_logout(); return 1; }
    if (retry_at) return 1;
    if (source < 0) {
        if (key < 32 || key >= 127) return 1;
        select_source(serial);
    }
    if (exists(current)) activity = timer_ticks();
    if (key == '\r' || key == '\n') submit();
    else if (key == 3 || key == 27) {
        // ESC в UART также начинает ANSI-последовательность; ответы терминала не вводятся как команды.
        if (serial && key == 27) return 1;
        clear_input();
        if (form == Old || ((form == New || form == Confirm) && !enrolling)) {
            console_putc('\n');
            cancel_change();
        } else {
            if (form == Login) form = Name;
            if (!exists(current)) { source = -1; console_serial_access(1); }
            screen();
        }
    } else if (key == '\b' || key == 127) {
        if (length) {
            input[--length] = 0;
            console_putc('\b');
        }
    } else if (key >= 32 && key < 127 && !too_long) {
        if (length == (form == Name ? ACCOUNT_NAME_MAX : max_password)) too_long = true;
        else {
            input[length++] = char(key);
            console_putc(form == Name ? char(key) : '*');
        }
    }
    return 1;
}

extern "C" void accounts_identity() {
    console_write(accounts_name()); console_write("  ");
    auth_line(accounts_admin() ? local("администратор", "administrator") : local("пользователь", "user"));
}

extern "C" void accounts_autolock(const char *minutes) {
    if (!minutes) {
        console_uint(users[current].minutes, 10);
        auth_line(local(" мин. до автоблокировки (0 = отключена)", " min to auto-lock (0 = off)"));
        return;
    }
    unsigned value = 0;
    for (const char *p = minutes; *p >= '0' && *p <= '9'; ++p) {
        value = 10 * value + unsigned(*p - '0');
        if (value > 120) break;
        if (!p[1]) { users[current].minutes = value; accounts_autolock(nullptr); return; }
    }
    auth_line("autolock [0..120]");
}

extern "C" void accounts_password() {
    target = current;
    pending = users[current].account;
    form = Old;
    show_prompt();
}

extern "C" void accounts_command(unsigned argc, char **argv) {
    const char *operation = argc > 1 ? argv[1] : "list";
    if (argc <= 2 && !strcmp(operation, "list")) {
        for (const auto &user : users) if (user.account.name[0]) {
            console_write(user.account.name); console_write("  "); auth_line(user.account.admin ? "admin" : "user");
        }
    } else if (argc >= 3 && valid_name(argv[2])) {
        unsigned slot = find(argv[2]);
        if (argc == 3 && !strcmp(operation, "remove") && slot != no_user && slot != current) {
            target = slot;
            remove_pending = true;
            form = Old;
            show_prompt();
            return;
        }
        if (argc == 3 && !strcmp(operation, "reset") && slot != no_user && slot != current) {
            target = slot;
            pending = users[slot].account;
            form = Old;
            show_prompt();
            return;
        }
        if (argc <= 4 && !strcmp(operation, "add") && slot == no_user &&
            (argc == 3 || !strcmp(argv[3], "user") || !strcmp(argv[3], "admin"))) {
            for (unsigned i = 0; i < ACCOUNT_MAX; ++i) if (!exists(i)) {
                target = i;
                memcpy(pending.name, argv[2], strlen(argv[2]) + 1);
                pending.admin = argc == 4 && !strcmp(argv[3], "admin");
                form = Old;
                show_prompt();
                return;
            }
        }
        auth_line(local("Операция недоступна: проверь имя, состояние записи и лимит в 8 пользователей.",
                   "Operation unavailable: check the name, account state and 8-user limit."));
    } else auth_line("users list | add <name> [user|admin] | reset <name> | remove <name>");
}

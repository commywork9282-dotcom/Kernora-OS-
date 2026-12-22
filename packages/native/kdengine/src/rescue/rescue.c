// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <linux/input.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { MAX_DEVICES = 64, RETRY_MS = 500, RETRIES = 20 };

enum {
    CTRL_LEFT = 1 << 0,
    CTRL_RIGHT = 1 << 1,
    ALT_LEFT = 1 << 2,
    ALT_RIGHT = 1 << 3,
    SHIFT_LEFT = 1 << 4,
    SHIFT_RIGHT = 1 << 5,
    F12 = 1 << 6,
};

struct watched_key {
    unsigned short code;
    unsigned bit;
};

static const struct watched_key watched[] = {
    {KEY_LEFTCTRL, CTRL_LEFT},   {KEY_RIGHTCTRL, CTRL_RIGHT},   {KEY_LEFTALT, ALT_LEFT}, {KEY_RIGHTALT, ALT_RIGHT},
    {KEY_LEFTSHIFT, SHIFT_LEFT}, {KEY_RIGHTSHIFT, SHIFT_RIGHT}, {KEY_F12, F12},
};
enum { WATCHED = sizeof watched / sizeof watched[0] };

struct device {
    char name[32];
    int fd;
    bool fifo;
    bool dropped;
    unsigned held;
    size_t partial;
    unsigned char buffer[sizeof(struct input_event)];
};

struct pending {
    char name[32];
    int tries;
};

struct options {
    const char *state;
    const char *input;
    const char *collect;
    const char *restart;
    bool testing;
    bool realtime;
};

static struct options options = {
    .state = "/var/lib/kernora/kdp",
    .input = "/dev/input",
    .collect = "/usr/libexec/kernora/kdp-collect-logs",
    .restart = NULL,
    .testing = false,
    .realtime = true,
};

static struct device devices[MAX_DEVICES];
static struct pending waiting[MAX_DEVICES];
static int input_dir = -1;

static long long now_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1000LL + now.tv_nsec / 1000000;
}

static bool combination(void)
{
    unsigned held = 0;
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (devices[i].fd >= 0) {
            held |= devices[i].held;
        }
    }
    return (held & (CTRL_LEFT | CTRL_RIGHT)) && (held & (ALT_LEFT | ALT_RIGHT)) && (held & (SHIFT_LEFT | SHIFT_RIGHT)) && (held & F12);
}

static bool bit_set(const unsigned long *bits, unsigned code)
{
    const unsigned width = 8 * sizeof *bits;
    return bits[code / width] >> (code % width) & 1;
}

static void read_held(struct device *device)
{
    unsigned long keys[KEY_MAX / (8 * sizeof(unsigned long)) + 1] = {0};
    device->held = 0;
    if (device->fifo || ioctl(device->fd, EVIOCGKEY(sizeof keys), keys) < 0) {
        return;
    }
    for (int i = 0; i < WATCHED; i++) {
        if (bit_set(keys, watched[i].code)) {
            device->held |= watched[i].bit;
        }
    }
}

static void drop_device(struct device *device)
{
    close(device->fd);
    memset(device, 0, sizeof *device);
    device->fd = -1;
}

static struct device *find_device(const char *name)
{
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (devices[i].fd >= 0 && strcmp(devices[i].name, name) == 0) {
            return &devices[i];
        }
    }
    return NULL;
}

static bool event_name(const char *name)
{
    return strncmp(name, "event", 5) == 0 && name[5] != '\0' && strlen(name) < sizeof devices[0].name;
}

static void stop_waiting(const char *name)
{
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (strcmp(waiting[i].name, name) == 0) {
            waiting[i].name[0] = '\0';
        }
    }
}

static void wait_for(const char *name)
{
    struct pending *spare = NULL;
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (strcmp(waiting[i].name, name) == 0) {
            return;
        }
        if (!spare && waiting[i].name[0] == '\0') {
            spare = &waiting[i];
        }
    }
    if (spare) {
        memcpy(spare->name, name, strlen(name) + 1);
        spare->tries = RETRIES;
    }
}

static bool add_device(const char *name)
{
    if (find_device(name)) {
        return true;
    }
    int fd = openat(input_dir, name, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
    if (fd < 0) {
        return errno == ENOENT || errno == ENXIO || errno == ENODEV;
    }
    struct stat info;
    if (fstat(fd, &info) < 0) {
        close(fd);
        return true;
    }
    const bool fifo = options.testing && S_ISFIFO(info.st_mode);
    if (!fifo) {
        unsigned long keys[KEY_MAX / (8 * sizeof(unsigned long)) + 1] = {0};
        if (!S_ISCHR(info.st_mode) || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || !bit_set(keys, KEY_F12)) {
            close(fd);
            return true;
        }
    }
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (devices[i].fd < 0) {
            struct device *device = &devices[i];
            memset(device, 0, sizeof *device);
            memcpy(device->name, name, strlen(name) + 1);
            device->fd = fd;
            device->fifo = fifo;
            read_held(device);
            return true;
        }
    }
    close(fd);
    return true;
}

static void discover(const char *name)
{
    if (event_name(name)) {
        if (add_device(name)) {
            stop_waiting(name);
        } else {
            wait_for(name);
        }
    }
}

static bool retry_waiting(void)
{
    bool left = false;
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (waiting[i].name[0] == '\0') {
            continue;
        }
        if (add_device(waiting[i].name) || --waiting[i].tries <= 0) {
            waiting[i].name[0] = '\0';
        } else {
            left = true;
        }
    }
    return left;
}

static void scan(void)
{
    int copy = openat(input_dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *dir = copy < 0 ? NULL : fdopendir(copy);
    if (!dir) {
        if (copy >= 0) {
            close(copy);
        }
        return;
    }
    for (struct dirent *entry = readdir(dir); entry; entry = readdir(dir)) {
        discover(entry->d_name);
    }
    closedir(dir);
}

static void handle_event(struct device *device, const struct input_event *event)
{
    if (event->type == EV_SYN) {
        if (event->code == SYN_DROPPED) {
            device->dropped = true;
        } else if (event->code == SYN_REPORT && device->dropped) {
            device->dropped = false;
            read_held(device);
        }
        return;
    }
    if (event->type != EV_KEY || device->dropped) {
        return;
    }
    for (int i = 0; i < WATCHED; i++) {
        if (watched[i].code == event->code) {
            if (event->value) {
                device->held |= watched[i].bit;
            } else {
                device->held &= ~watched[i].bit;
            }
        }
    }
}

static bool read_device(struct device *device)
{
    for (;;) {
        ssize_t got = read(device->fd, device->buffer + device->partial, sizeof device->buffer - device->partial);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno != EAGAIN) {
                drop_device(device);
            }
            return combination();
        }
        if (got == 0) {
            drop_device(device);
            return combination();
        }
        device->partial += (size_t)got;
        if (device->partial == sizeof device->buffer) {
            struct input_event event;
            memcpy(&event, device->buffer, sizeof event);
            explicit_bzero(device->buffer, sizeof device->buffer);
            device->partial = 0;
            handle_event(device, &event);
            explicit_bzero(&event, sizeof event);
            if (combination()) {
                return true;
            }
        }
    }
}

static void read_changes(int watch)
{
    _Alignas(struct inotify_event) char buffer[4096];
    for (;;) {
        ssize_t got = read(watch, buffer, sizeof buffer);
        if (got <= 0) {
            return;
        }
        for (char *at = buffer; at < buffer + got;) {
            const struct inotify_event *event = (const struct inotify_event *)at;
            if (event->mask & IN_Q_OVERFLOW) {
                scan();
            } else if (event->len > 0) {
                if (event->mask & (IN_DELETE | IN_MOVED_FROM)) {
                    struct device *device = find_device(event->name);
                    if (device) {
                        drop_device(device);
                    }
                    stop_waiting(event->name);
                } else {
                    discover(event->name);
                }
            }
            at += sizeof *event + event->len;
        }
    }
}

static bool write_all(int fd, const char *text)
{
    size_t left = strlen(text);
    while (left > 0) {
        ssize_t done = write(fd, text, left);
        if (done < 0 && errno == EINTR) {
            continue;
        }
        if (done <= 0) {
            return false;
        }
        text += done;
        left -= (size_t)done;
    }
    return true;
}

static void write_reason(int state)
{
    char text[64];
    struct tm utc;
    const time_t now = time(NULL);
    gmtime_r(&now, &utc);
    strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ keys\n", &utc);
    int fd = openat(state, ".last-rescue.new", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0) {
        return;
    }
    const bool written = write_all(fd, text) && fsync(fd) == 0;
    close(fd);
    if (written) {
        renameat(state, ".last-rescue.new", state, "last-rescue");
    }
}

enum step_result { STEP_DONE = 0, STEP_WAS_OFF = 1, STEP_FAILED = 2 };

static int turn_off(void)
{
    int state = open(options.state, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (state < 0) {
        return errno == ENOENT ? STEP_WAS_OFF : STEP_FAILED;
    }
    if (unlinkat(state, "enabled", 0) < 0) {
        return errno == ENOENT ? STEP_WAS_OFF : STEP_FAILED;
    }
    const bool kept = fsync(state) == 0;
    write_reason(state);
    fsync(state);
    close(state);
    return kept ? STEP_DONE : STEP_FAILED;
}

static int write_everything(void)
{
    sync();
    return STEP_DONE;
}

static int run_program(const char *program, char *const arguments[])
{
    char *environment[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "LANG=C.UTF-8", NULL};
    execve(program, arguments, environment);
    return 127;
}

static int collect_logs(void)
{
    return run_program(options.collect, (char *[]){"kdp-collect-logs", "keys", NULL});
}

static int test_restart(void)
{
    return run_program(options.restart, (char *[]){"restart", NULL});
}

static int ask_for_restart(void)
{
    return run_program("/usr/bin/systemctl", (char *[]){"systemctl", "reboot", NULL});
}

static int run_step(int (*step)(void), int milliseconds)
{
    pid_t child = fork();
    if (child < 0) {
        return STEP_FAILED;
    }
    if (child == 0) {
        const struct sched_param normal = {0};
        sched_setscheduler(0, SCHED_OTHER, &normal);
        signal(SIGPIPE, SIG_DFL);
        setpgid(0, 0);
        _exit(step());
    }
    const long long end = now_ms() + milliseconds;
    int status = 0;
    while (waitpid(child, &status, WNOHANG) == 0) {
        if (now_ms() >= end) {
            kill(-child, SIGKILL);
            kill(child, SIGKILL);
            return STEP_FAILED;
        }
        poll(NULL, 0, 20);
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : STEP_FAILED;
}

static void rescue(void)
{
    if (run_step(turn_off, 5000) == STEP_WAS_OFF) {
        return;
    }
    run_step(collect_logs, 15000);
    if (options.restart) {
        run_step(test_restart, 5000);
        return;
    }
    run_step(write_everything, 5000);
    run_step(ask_for_restart, 5000);
    poll(NULL, 0, 15000);
    reboot(RB_AUTOBOOT);
}

static bool parse(int count, char **values)
{
    static const struct option names[] = {
        {"state", required_argument, NULL, 's'},   {"input-dir", required_argument, NULL, 'i'}, {"collect", required_argument, NULL, 'c'},
        {"reboot", required_argument, NULL, 'r'},  {"no-realtime", no_argument, NULL, 'n'},     {NULL, 0, NULL, 0},
    };
    for (int choice; (choice = getopt_long(count, values, "", names, NULL)) != -1;) {
        options.testing = true;
        switch (choice) {
        case 's': options.state = optarg; break;
        case 'i': options.input = optarg; break;
        case 'c': options.collect = optarg; break;
        case 'r': options.restart = optarg; break;
        case 'n': options.realtime = false; break;
        default: return false;
        }
    }
    if (options.testing && getenv("INVOCATION_ID") && geteuid() == 0) {
        fputs("kernora-rescue: test options are refused in the service\n", stderr);
        return false;
    }
    return optind == count;
}

static void become_ready(void)
{
    if (options.realtime) {
        const struct sched_param urgent = {.sched_priority = 10};
        sched_setscheduler(0, SCHED_FIFO, &urgent);
        mlockall(MCL_CURRENT | MCL_FUTURE);
    }
    fputs("kernora-rescue: watching for Ctrl+Alt+Shift+F12\n", stderr);
}

int main(int count, char **values)
{
    if (!parse(count, values)) {
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < MAX_DEVICES; i++) {
        devices[i].fd = -1;
    }
    input_dir = open(options.input, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    int watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (input_dir < 0 || watch < 0
        || inotify_add_watch(watch, options.input, IN_CREATE | IN_ATTRIB | IN_MOVED_TO | IN_DELETE | IN_MOVED_FROM | IN_ONLYDIR) < 0) {
        perror("kernora-rescue");
        return 1;
    }
    scan();
    become_ready();

    bool armed = !combination();
    bool retry = retry_waiting();
    for (;;) {
        struct pollfd polled[MAX_DEVICES + 1];
        struct device *owner[MAX_DEVICES + 1];
        nfds_t used = 0;
        polled[used] = (struct pollfd){.fd = watch, .events = POLLIN};
        owner[used++] = NULL;
        for (int i = 0; i < MAX_DEVICES; i++) {
            if (devices[i].fd >= 0) {
                polled[used] = (struct pollfd){.fd = devices[i].fd, .events = POLLIN};
                owner[used++] = &devices[i];
            }
        }
        const int ready = poll(polled, used, retry ? RETRY_MS : -1);
        if (ready < 0 && errno != EINTR) {
            perror("kernora-rescue");
            return 1;
        }
        bool pressed = false;
        for (nfds_t i = 1; ready > 0 && i < used; i++) {
            if (polled[i].revents) {
                pressed = read_device(owner[i]) || pressed;
            }
        }
        if (ready > 0 && polled[0].revents) {
            read_changes(watch);
        }
        retry = retry_waiting();
        if (pressed && armed) {
            armed = false;
            rescue();
        } else if (!combination()) {
            armed = true;
        }
    }
}

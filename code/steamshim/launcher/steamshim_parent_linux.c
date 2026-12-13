#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef enum ShimCmd {
    SHIMCMD_BYE = 0,
    SHIMCMD_PUMP,
    SHIMCMD_REQUESTSTATS,
    SHIMCMD_STORESTATS,
    SHIMCMD_SETACHIEVEMENT,
    SHIMCMD_GETACHIEVEMENT,
    SHIMCMD_RESETSTATS,
    SHIMCMD_SETSTATI,
    SHIMCMD_GETSTATI,
    SHIMCMD_SETSTATF,
    SHIMCMD_GETSTATF,
    SHIMCMD_RESTARTAPP,
    SHIMCMD_SETRICHPRESENCE
} ShimCmd;

typedef enum ShimEvent {
    SHIMEVENT_BYE = 0,
    SHIMEVENT_STATSRECEIVED,
    SHIMEVENT_STATSSTORED,
    SHIMEVENT_SETACHIEVEMENT,
    SHIMEVENT_GETACHIEVEMENT,
    SHIMEVENT_RESETSTATS,
    SHIMEVENT_SETSTATI,
    SHIMEVENT_GETSTATI,
    SHIMEVENT_SETSTATF,
    SHIMEVENT_GETSTATF,
    SHIMEVENT_APPRESTARTED,
    SHIMEVENT_SETRICHPRESENCE
} ShimEvent;

typedef bool (*fn_SteamAPI_Init)(void);
typedef void (*fn_SteamAPI_Shutdown)(void);
typedef void (*fn_SteamAPI_RunCallbacks)(void);
typedef void *(*fn_SteamAPI_Accessor)(void);
typedef bool (*fn_ISteamUserStats_RequestCurrentStats)(void *);
typedef bool (*fn_ISteamUserStats_SetAchievement)(void *, const char *);
typedef bool (*fn_ISteamUserStats_ClearAchievement)(void *, const char *);
typedef bool (*fn_ISteamUserStats_StoreStats)(void *);
typedef bool (*fn_ISteamUserStats_ResetAllStats)(void *, bool);
typedef bool (*fn_ISteamFriends_SetRichPresence)(void *, const char *, const char *);

static struct {
    void *dl;
    bool initialized;
    fn_SteamAPI_Init init;
    fn_SteamAPI_Shutdown shutdown;
    fn_SteamAPI_RunCallbacks run_callbacks;
    void *user_stats;
    void *friends;
    fn_ISteamUserStats_RequestCurrentStats request_stats;
    fn_ISteamUserStats_SetAchievement set_achievement;
    fn_ISteamUserStats_ClearAchievement clear_achievement;
    fn_ISteamUserStats_StoreStats store_stats;
    fn_ISteamUserStats_ResetAllStats reset_all_stats;
    fn_ISteamFriends_SetRichPresence set_rich_presence;
} g_steam;

static void *resolve_any(void *dl, const char **names, size_t count) {
    for (size_t i = 0; i < count; i++) {
        void *sym = dlsym(dl, names[i]);
        if (sym) {
            return sym;
        }
    }
    return NULL;
}

static void init_steam(void) {
    setenv("SteamAppId", "1379630", 0);
    setenv("SteamGameId", "1379630", 0);

    const char *candidates[] = {"./lib/libsteam_api.so", "./libsteam_api.so", "libsteam_api.so"};
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        g_steam.dl = dlopen(candidates[i], RTLD_NOW | RTLD_LOCAL);
        if (g_steam.dl) {
            break;
        }
    }
    if (!g_steam.dl) {
        fprintf(stderr, "launcher: libsteam_api.so not found (%s); running without Steam overlay/achievements.\n", dlerror());
        return;
    }

    g_steam.init = (fn_SteamAPI_Init)dlsym(g_steam.dl, "SteamAPI_Init");
    g_steam.shutdown = (fn_SteamAPI_Shutdown)dlsym(g_steam.dl, "SteamAPI_Shutdown");
    g_steam.run_callbacks = (fn_SteamAPI_RunCallbacks)dlsym(g_steam.dl, "SteamAPI_RunCallbacks");

    if (!g_steam.init || !g_steam.init()) {
        fprintf(stderr, "launcher: SteamAPI_Init() failed; running without Steam.\n");
        return;
    }
    g_steam.initialized = true;

    const char *user_stats_syms[] = {
        "SteamAPI_SteamUserStats_v012",
        "SteamAPI_SteamUserStats_v013",
        "SteamAPI_SteamUserStats_v011"
    };
    fn_SteamAPI_Accessor get_user_stats = (fn_SteamAPI_Accessor)resolve_any(
        g_steam.dl, user_stats_syms, sizeof(user_stats_syms) / sizeof(user_stats_syms[0]));
    if (get_user_stats) {
        g_steam.user_stats = get_user_stats();
    }

    const char *friends_syms[] = {
        "SteamAPI_SteamFriends_v017",
        "SteamAPI_SteamFriends_v018",
        "SteamAPI_SteamFriends_v016",
        "SteamAPI_SteamFriends_v015"
    };
    fn_SteamAPI_Accessor get_friends = (fn_SteamAPI_Accessor)resolve_any(
        g_steam.dl, friends_syms, sizeof(friends_syms) / sizeof(friends_syms[0]));
    if (get_friends) {
        g_steam.friends = get_friends();
    }

    g_steam.request_stats = (fn_ISteamUserStats_RequestCurrentStats)dlsym(g_steam.dl, "SteamAPI_ISteamUserStats_RequestCurrentStats");
    g_steam.set_achievement = (fn_ISteamUserStats_SetAchievement)dlsym(g_steam.dl, "SteamAPI_ISteamUserStats_SetAchievement");
    g_steam.clear_achievement = (fn_ISteamUserStats_ClearAchievement)dlsym(g_steam.dl, "SteamAPI_ISteamUserStats_ClearAchievement");
    g_steam.store_stats = (fn_ISteamUserStats_StoreStats)dlsym(g_steam.dl, "SteamAPI_ISteamUserStats_StoreStats");
    g_steam.reset_all_stats = (fn_ISteamUserStats_ResetAllStats)dlsym(g_steam.dl, "SteamAPI_ISteamUserStats_ResetAllStats");
    g_steam.set_rich_presence = (fn_ISteamFriends_SetRichPresence)dlsym(g_steam.dl, "SteamAPI_ISteamFriends_SetRichPresence");
}

static int write_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    while (len > 0) {
        ssize_t w = write(fd, p, len);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += w;
        len -= (size_t)w;
    }
    return 0;
}

static int read_all(int fd, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    while (len > 0) {
        ssize_t r = read(fd, p, len);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) return 0;
        p += r;
        len -= (size_t)r;
    }
    return 1;
}

static void send_event_2(int fd, uint8_t ev, uint8_t okay) {
    uint8_t pkt[3] = { 2, ev, okay };
    write_all(fd, pkt, sizeof(pkt));
}

static void handle_cmd(int write_fd, const uint8_t *buf, uint8_t len) {
    if (len == 0) return;
    uint8_t cmd = buf[0];
    switch ((ShimCmd)cmd) {
        case SHIMCMD_BYE:
            break;
        case SHIMCMD_PUMP:
            if (g_steam.initialized && g_steam.run_callbacks) {
                g_steam.run_callbacks();
            }
            break;
        case SHIMCMD_REQUESTSTATS: {
            bool ok = false;
            if (g_steam.initialized && g_steam.user_stats && g_steam.request_stats) {
                ok = g_steam.request_stats(g_steam.user_stats);
            }
            send_event_2(write_fd, SHIMEVENT_STATSRECEIVED, ok ? 1 : 0);
            break;
        }
        case SHIMCMD_STORESTATS: {
            bool ok = false;
            if (g_steam.initialized && g_steam.user_stats && g_steam.store_stats) {
                ok = g_steam.store_stats(g_steam.user_stats);
            }
            send_event_2(write_fd, SHIMEVENT_STATSSTORED, ok ? 1 : 0);
            break;
        }
        case SHIMCMD_SETACHIEVEMENT: {
            if (len < 3) break;
            uint8_t enable = buf[1];
            const char *name = (const char *)(buf + 2);
            bool ok = false;
            if (g_steam.initialized && g_steam.user_stats) {
                if (enable && g_steam.set_achievement) {
                    ok = g_steam.set_achievement(g_steam.user_stats, name);
                } else if (!enable && g_steam.clear_achievement) {
                    ok = g_steam.clear_achievement(g_steam.user_stats, name);
                }
            }
            uint8_t pkt[260];
            size_t nlen = strlen(name) + 1;
            if (nlen > 250) nlen = 250;
            pkt[0] = (uint8_t)(3 + nlen);
            pkt[1] = SHIMEVENT_SETACHIEVEMENT;
            pkt[2] = ok ? 1 : 0;
            pkt[3] = enable ? 1 : 0;
            memcpy(pkt + 4, name, nlen);
            pkt[3 + nlen] = '\0';
            write_all(write_fd, pkt, (size_t)pkt[0] + 1);
            break;
        }
        case SHIMCMD_RESETSTATS: {
            uint8_t also = (len >= 2) ? buf[1] : 0;
            bool ok = false;
            if (g_steam.initialized && g_steam.user_stats && g_steam.reset_all_stats) {
                ok = g_steam.reset_all_stats(g_steam.user_stats, also != 0);
            }
            send_event_2(write_fd, SHIMEVENT_RESETSTATS, ok ? 1 : 0);
            break;
        }
        case SHIMCMD_SETRICHPRESENCE: {
            if (len < 3) break;
            const char *key = (const char *)(buf + 1);
            size_t klen = strnlen(key, (size_t)(len - 1));
            if (1 + klen + 1 >= len) break;
            const char *val = (const char *)(buf + 1 + klen + 1);
            bool ok = false;
            if (g_steam.initialized && g_steam.friends && g_steam.set_rich_presence) {
                ok = g_steam.set_rich_presence(g_steam.friends, key, val);
            }
            send_event_2(write_fd, SHIMEVENT_SETRICHPRESENCE, ok ? 1 : 0);
            break;
        }
        default:
            break;
    }
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    init_steam();

    int p2c[2];
    int c2p[2];
    if (pipe(p2c) != 0 || pipe(c2p) != 0) {
        perror("launcher: pipe");
        return 1;
    }

    char exe_dir[PATH_MAX];
    ssize_t elen = readlink("/proc/self/exe", exe_dir, sizeof(exe_dir) - 1);
    if (elen <= 0) {
        perror("launcher: readlink");
        return 1;
    }
    exe_dir[elen] = '\0';
    char *slash = strrchr(exe_dir, '/');
    if (slash) *slash = '\0';

    char game_bin[PATH_MAX];
    snprintf(game_bin, sizeof(game_bin), "%s/RealRTCW.x86_64", exe_dir);

    pid_t pid = fork();
    if (pid < 0) {
        perror("launcher: fork");
        return 1;
    }

    if (pid == 0) {
        close(p2c[1]);
        close(c2p[0]);

        char rbuf[32], wbuf[32];
        snprintf(rbuf, sizeof(rbuf), "%d", p2c[0]);
        snprintf(wbuf, sizeof(wbuf), "%d", c2p[1]);
        setenv("STEAMSHIM_READHANDLE", rbuf, 1);
        setenv("STEAMSHIM_WRITEHANDLE", wbuf, 1);

        argv[0] = game_bin;
        execv(game_bin, argv);
        perror("launcher: execv RealRTCW.x86_64");
        _exit(127);
    }

    close(p2c[0]);
    close(c2p[1]);

    uint8_t cmd_buf[256];
    for (;;) {
        uint8_t len = 0;
        int r = read_all(c2p[0], &len, 1);
        if (r <= 0) break;
        if (len > 0) {
            r = read_all(c2p[0], cmd_buf, len);
            if (r <= 0) break;
            if (cmd_buf[0] == SHIMCMD_BYE) break;
            handle_cmd(p2c[1], cmd_buf, len);
        }
    }

    close(p2c[1]);
    close(c2p[0]);

    int status = 0;
    waitpid(pid, &status, 0);

    if (g_steam.initialized && g_steam.shutdown) {
        g_steam.shutdown();
    }
    if (g_steam.dl) {
        dlclose(g_steam.dl);
    }

    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 1;
}

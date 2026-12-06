/* regional_cli.c: configure preferences and prepare the OpenLook session. */
#define _POSIX_C_SOURCE 200809L
#include "regional.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
usage(FILE *out)
{
    fprintf(out,
        "Usage: openlook-regional [--show | --list | --list-timezones]\n"
        "       openlook-regional --set PROFILE [--apply-keyboard]\n"
        "       openlook-regional [--keyboard PROFILE] [--time PROFILE]\n"
        "                         [--numeric PROFILE] [--currency PROFILE]\n"
        "                         [--timezone ZONE|system]\n"
        "                         [--apply-keyboard]\n"
        "       openlook-regional --session COMMAND [ARGUMENT...]\n"
        "Profiles: system, us, gb, de, fr, it, es, si\n"
        "Selections are saved per user. Formats/timezone apply next login.\n"
        "--apply-keyboard changes the current X11 layout.\n");
}

int
main(int argc, char **argv)
{
    Regional_settings settings;
    char error[512];
    int changed = 0, apply = 0;

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        usage(stdout);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        for (size_t i = 0; i < regional_profile_count; ++i)
            printf("%-7s %-20s %s\n", regional_profiles[i].id,
                   regional_profiles[i].label,
                   regional_profiles[i].locale ? regional_profiles[i].locale :
                   "inherited");
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--list-timezones") == 0) {
        for (size_t i = 0; i < regional_timezone_count; ++i)
            puts(i ? regional_timezones[i] : "system");
        puts("Other installed IANA zoneinfo names are also accepted.");
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "--session") == 0) {
        if (argc < 3) {
            usage(stderr);
            return 2;
        }
        if (regional_load(&settings, error, sizeof(error)) < 0)
            fprintf(stderr, "openlook: %s; using inherited settings.\n", error);
        regional_environment(&settings);
        if (regional_keyboard(&settings, error, sizeof(error)) < 0)
            fprintf(stderr, "openlook: %s\n", error);
        execvp(argv[2], argv + 2);
        fprintf(stderr, "openlook: cannot start %s: %s\n", argv[2],
                strerror(errno));
        return 127;
    }
    if (regional_load(&settings, error, sizeof(error)) < 0) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "--show") == 0)) {
        for (int field = 0; field < REG_COUNT; ++field)
            printf("%s=%s\n", regional_keys[field],
                   regional_profiles[settings.choice[field]].id);
        printf("timezone=%s\n", settings.timezone[0] ? settings.timezone : "system");
        return 0;
    }
    for (int arg = 1; arg < argc; ++arg) {
        int field, profile;
        if (strcmp(argv[arg], "--apply-keyboard") == 0) {
            apply = 1;
            continue;
        }
        if (strcmp(argv[arg], "--timezone") == 0) {
            if (++arg == argc || strlen(argv[arg]) >= sizeof(settings.timezone)) {
                usage(stderr);
                return 2;
            }
            strcpy(settings.timezone, strcmp(argv[arg], "system") ? argv[arg] : "");
            changed = 1;
            continue;
        }
        for (field = 0; field < REG_COUNT; ++field)
            if (strncmp(argv[arg], "--", 2) == 0 &&
                strcmp(argv[arg] + 2, regional_keys[field]) == 0)
                break;
        if ((field == REG_COUNT && strcmp(argv[arg], "--set") != 0) ||
            arg + 1 == argc || (profile = regional_profile(argv[arg + 1])) < 0) {
            usage(stderr);
            return 2;
        }
        if (field == REG_COUNT) {
            for (int i = 0; i < REG_COUNT; ++i)
                settings.choice[i] = profile;
            if (profile == 0)
                settings.timezone[0] = '\0';
        } else {
            settings.choice[field] = profile;
        }
        ++arg;
        changed = 1;
    }
    if ((changed && regional_validate(&settings, error, sizeof(error)) < 0) ||
        (apply && regional_keyboard(&settings, error, sizeof(error)) < 0) ||
        (changed && regional_save(&settings, error, sizeof(error)) < 0)) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    return 0;
}

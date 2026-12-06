/* timezone.c: per-user IANA zone validation and single-threaded UI previews.
 * Only installed TZif data is accepted; no paths outside the zoneinfo tree. */
#define _GNU_SOURCE
#include "regional.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

const char *const regional_timezones[] = {
    "", "UTC", "America/New_York", "America/Chicago", "America/Denver",
    "America/Los_Angeles", "America/Anchorage", "Pacific/Honolulu",
    "Europe/London", "Europe/Berlin", "Europe/Paris", "Europe/Rome",
    "Europe/Madrid", "Atlantic/Canary", "Europe/Ljubljana"
};
const size_t regional_timezone_count =
    sizeof(regional_timezones) / sizeof(regional_timezones[0]);

int
regional_timezone_validate(const char *zone, char *error, size_t size)
{
    static const char root[] = "/usr/share/zoneinfo/";
    char path[PATH_MAX], resolved[PATH_MAX], magic[4];
    struct stat st;
    if (!zone[0])
        return 0;
    if (strlen(zone) >= REG_TIMEZONE_SIZE || zone[0] == '/' ||
        strspn(zone, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                     "0123456789/_+-") != strlen(zone)) {
        snprintf(error, size, "Use an IANA timezone name, e.g. Europe/Ljubljana.");
        return -1;
    }
    snprintf(path, sizeof(path), "%s%s", root, zone);
    if (!realpath(path, resolved) ||
        strncmp(resolved, root, sizeof(root) - 1) ||
        stat(resolved, &st) < 0 || !S_ISREG(st.st_mode)) {
        snprintf(error, size, "Timezone '%s' is unavailable. Check tzdata.", zone);
        return -1;
    }
    FILE *file = fopen(resolved, "rb");
    if (!file) {
        snprintf(error, size, "Cannot read timezone: %s", strerror(errno));
        return -1;
    }
    int valid = fread(magic, 1, sizeof(magic), file) == sizeof(magic) &&
                memcmp(magic, "TZif", sizeof(magic)) == 0;
    fclose(file);
    if (!valid) {
        snprintf(error, size, "'%s' is not a timezone data file.", zone);
        return -1;
    }
    return 0;
}

int
regional_timezone_environment(const char *zone, char *error, size_t size)
{
    if (regional_timezone_validate(zone, error, size) < 0)
        return -1;
    if (zone[0] && setenv("TZ", zone, 1) < 0) {
        snprintf(error, size, "Cannot set timezone: %s", strerror(errno));
        return -1;
    }
    tzset();
    return 0;
}

void
regional_timezone_preview(const char *zone, char *text, size_t size)
{
    if (regional_timezone_validate(zone, text, size) < 0)
        return;
    const char *inherited = getenv("TZ");
    char *saved = inherited ? strdup(inherited) : NULL;
    if (inherited && !saved) {
        snprintf(text, size, "Cannot allocate timezone preview.");
        return;
    }
    if (regional_timezone_environment(zone, text, size) == 0) {
        time_t now = time(NULL);
        struct tm local;
        if (!localtime_r(&now, &local) ||
            !strftime(text, size, "%Y-%m-%d %H:%M %Z (%z)", &local))
            snprintf(text, size, "Timezone preview unavailable.");
    }
    int result = saved ? setenv("TZ", saved, 1) : unsetenv("TZ");
    if (result < 0)
        snprintf(text, size, "Cannot restore timezone: %s", strerror(errno));
    free(saved);
    tzset();
}

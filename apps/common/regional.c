/* regional.c: validated data-only preferences; never execute configuration text. */
#define _GNU_SOURCE
#include "regional.h"

#include <errno.h>
#include <fcntl.h>
#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

const Regional_profile regional_profiles[] = {
    { "system", "Use system settings", NULL, NULL },
    { "us", "US English", "us", "en_US.UTF-8" },
    { "gb", "UK English", "gb", "en_GB.UTF-8" },
    { "de", "German", "de", "de_DE.UTF-8" },
    { "fr", "French", "fr", "fr_FR.UTF-8" },
    { "it", "Italian", "it", "it_IT.UTF-8" },
    { "es", "Spanish", "es", "es_ES.UTF-8" },
    { "si", "Slovenian", "si", "sl_SI.UTF-8" }
};
const size_t regional_profile_count =
    sizeof(regional_profiles) / sizeof(regional_profiles[0]);
const char *const regional_keys[REG_COUNT] = {
    "keyboard", "time", "numeric", "currency"
};
static const char *const locale_variables[REG_COUNT] = {
    NULL, "LC_TIME", "LC_NUMERIC", "LC_MONETARY"
};
static const int locale_masks[REG_COUNT] = {
    0, LC_TIME_MASK, LC_NUMERIC_MASK, LC_MONETARY_MASK
};

int
regional_profile(const char *id)
{
    for (size_t i = 0; i < regional_profile_count; ++i)
        if (strcmp(id, regional_profiles[i].id) == 0)
            return (int)i;
    return -1;
}

static int
settings_path(char *path, size_t size, char *error, size_t error_size)
{
    const char *base = getenv("XDG_CONFIG_HOME");
    const char *suffix = "/openlook/internationalization.conf";
    int length;

    if (base && base[0] == '/')
        length = snprintf(path, size, "%s%s", base, suffix);
    else {
        base = getenv("HOME");
        if (!base || base[0] != '/') {
            snprintf(error, error_size, "An absolute HOME is required.");
            return -1;
        }
        length = snprintf(path, size, "%s/.config%s", base, suffix);
    }
    if (length < 0 || (size_t)length >= size) {
        snprintf(error, error_size, "Settings path is too long.");
        return -1;
    }
    return 0;
}

int
regional_load(Regional_settings *settings, char *error, size_t size)
{
    char path[PATH_MAX], line[256], key[64], value[128], extra;
    Regional_settings parsed = {0};
    unsigned int seen = 0;
    unsigned int number = 0;
    FILE *file;

    memset(settings, 0, sizeof(*settings));
    if (settings_path(path, sizeof(path), error, size) < 0)
        return -1;
    file = fopen(path, "r");
    if (!file) {
        if (errno == ENOENT)
            return 0;
        snprintf(error, size, "Cannot read settings: %s", strerror(errno));
        return -1;
    }
    while (fgets(line, sizeof(line), file)) {
        char *start = line;
        int field, profile;
        ++number;
        while (*start == ' ' || *start == '\t')
            ++start;
        if (*start == '#' || *start == '\n' || !*start)
            continue;
        if (sscanf(start, "%63[^= \t]=%127s %c", key, value, &extra) != 2)
            goto invalid;
        if (strcmp(key, "timezone") == 0) {
            if (seen & (1U << REG_COUNT))
                goto invalid;
            if (strcmp(value, "system") != 0)
                memcpy(parsed.timezone, value, strlen(value) + 1);
            seen |= 1U << REG_COUNT;
            continue;
        }
        for (field = 0; field < REG_COUNT; ++field)
            if (strcmp(key, regional_keys[field]) == 0)
                break;
        profile = regional_profile(value);
        if (field == REG_COUNT || profile < 0 || (seen & (1U << field)))
            goto invalid;
        parsed.choice[field] = profile;
        seen |= 1U << field;
    }
    if (ferror(file)) {
        snprintf(error, size, "Cannot read settings: %s", strerror(errno));
        fclose(file);
        return -1;
    }
    fclose(file);
    *settings = parsed;
    return 0;

invalid:
    snprintf(error, size, "Invalid regional settings at line %u.", number);
    fclose(file);
    return -1;
}

int
regional_validate(const Regional_settings *settings, char *error, size_t size)
{
    if (regional_timezone_validate(settings->timezone, error, size) < 0)
        return -1;
    for (int field = 0; field < REG_COUNT; ++field) {
        int index = settings->choice[field];
        locale_t locale;
        if (index < 0 || (size_t)index >= regional_profile_count) {
            snprintf(error, size, "Invalid %s selection.", regional_keys[field]);
            return -1;
        }
        if (field == REG_KEYBOARD || index == 0)
            continue;
        locale = newlocale(locale_masks[field], regional_profiles[index].locale,
                           (locale_t)0);
        if (!locale) {
            snprintf(error, size, "Install %s with your system locale tool, "
                     "or use system settings.", regional_profiles[index].locale);
            return -1;
        }
        freelocale(locale);
    }
    return 0;
}

/* Create only missing directories; leave existing directory modes unchanged. */
static int
make_parent(char *path)
{
    for (char *p = path + 1; *p; ++p) {
        struct stat st;
        if (*p != '/')
            continue;
        *p = '\0';
        if (mkdir(path, 0700) < 0 && errno != EEXIST) {
            *p = '/';
            return -1;
        }
        if (stat(path, &st) < 0 || !S_ISDIR(st.st_mode)) {
            *p = '/';
            errno = ENOTDIR;
            return -1;
        }
        *p = '/';
    }
    return 0;
}

int
regional_save(const Regional_settings *settings, char *error, size_t size)
{
    char path[PATH_MAX], temporary[PATH_MAX + 16];
    int fd, failed = 0;
    FILE *file;

    if (regional_validate(settings, error, size) < 0 ||
        settings_path(path, sizeof(path), error, size) < 0)
        return -1;
    if (make_parent(path) < 0)
        goto failure;
    snprintf(temporary, sizeof(temporary), "%s.XXXXXX", path);
    fd = mkstemp(temporary);
    if (fd < 0)
        goto failure;
    file = fdopen(fd, "w");
    if (!file) {
        close(fd);
        unlink(temporary);
        goto failure;
    }
    for (int field = 0; field < REG_COUNT; ++field)
        if (fprintf(file, "%s=%s\n", regional_keys[field],
                    regional_profiles[settings->choice[field]].id) < 0)
            failed = 1;
    if (fprintf(file, "timezone=%s\n", settings->timezone[0] ?
                settings->timezone : "system") < 0)
        failed = 1;
    if (fflush(file) != 0 || fsync(fd) != 0)
        failed = 1;
    if (fclose(file) != 0)
        failed = 1;
    if (failed || rename(temporary, path) < 0) {
        unlink(temporary);
        goto failure;
    }
    return 0;

failure:
    snprintf(error, size, "Cannot save settings: %s", strerror(errno));
    return -1;
}

int
regional_keyboard(const Regional_settings *settings, char *error, size_t size)
{
    int index = settings->choice[REG_KEYBOARD], status;
    pid_t pid, result;
    if (!index)
        return 0;
    if (index < 0 || (size_t)index >= regional_profile_count) {
        snprintf(error, size, "Invalid keyboard selection.");
        return -1;
    }
    if (!getenv("DISPLAY") || !*getenv("DISPLAY")) {
        snprintf(error, size, "A running X11 session is required.");
        return -1;
    }
    pid = fork();
    if (pid == 0) {
        /* Empty variant prevents inheriting an incompatible prior variant.
         * Omitting -option preserves Compose and other existing XKB options. */
        execlp("setxkbmap", "setxkbmap", "-layout",
               regional_profiles[index].layout, "-variant", "", (char *)NULL);
        _exit(127);
    }
    if (pid < 0) {
        snprintf(error, size, "Cannot start keyboard setup: %s", strerror(errno));
        return -1;
    }
    do {
        result = waitpid(pid, &status, 0);
    } while (result < 0 && errno == EINTR);
    if (result < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        snprintf(error, size, "Keyboard setup failed. Check that setxkbmap and "
                 "XKB layout data are installed and DISPLAY is an X11 server.");
        return -1;
    }
    return 0;
}

void
regional_environment(const Regional_settings *settings)
{
    char error[256];
    if (regional_timezone_environment(settings->timezone, error, sizeof(error)) < 0)
        fprintf(stderr, "openlook: %s Keeping inherited timezone.\n", error);
    for (int field = REG_TIME; field < REG_COUNT; ++field) {
        int index = settings->choice[field];
        const char *name;
        locale_t locale;
        if (index <= 0 || (size_t)index >= regional_profile_count)
            continue;
        name = regional_profiles[index].locale;
        locale = newlocale(locale_masks[field], name, (locale_t)0);
        if (!locale) {
            fprintf(stderr, "openlook: %s unavailable; keeping inherited %s.\n",
                    name, locale_variables[field]);
            continue;
        }
        freelocale(locale);
        if (getenv("LC_ALL") && *getenv("LC_ALL")) {
            /* Preserve the inherited LC_ALL for all categories not overridden. */
            const char *all = getenv("LC_ALL");
            const char *categories[] = { "LC_CTYPE", "LC_MESSAGES", "LC_TIME",
                "LC_NUMERIC", "LC_MONETARY", "LC_COLLATE", "LC_PAPER",
                "LC_NAME", "LC_ADDRESS", "LC_TELEPHONE", "LC_MEASUREMENT",
                "LC_IDENTIFICATION" };
            for (size_t i = 0; i < sizeof(categories) / sizeof(categories[0]); ++i) {
                if (setenv(categories[i], all, 1) < 0) {
                    fprintf(stderr, "openlook: cannot preserve %s: %s\n",
                            categories[i], strerror(errno));
                    return; /* Keep LC_ALL effective if expansion failed. */
                }
            }
            if (unsetenv("LC_ALL") < 0) {
                fprintf(stderr, "openlook: cannot clear LC_ALL: %s\n",
                        strerror(errno));
                return;
            }
        }
        if (setenv(locale_variables[field], name, 1) < 0)
            fprintf(stderr, "openlook: cannot set %s: %s\n",
                    locale_variables[field], strerror(errno));
    }
}

void
regional_preview(const Regional_settings *settings, char *text, size_t size)
{
    char date[80] = "system", number[80] = "system", currency[80] = "system";
    for (int field = REG_TIME; field < REG_COUNT; ++field) {
        int index = settings->choice[field];
        locale_t locale;
        if (index <= 0 || (size_t)index >= regional_profile_count)
            continue;
        locale = newlocale(locale_masks[field], regional_profiles[index].locale,
                           (locale_t)0);
        if (!locale) {
            snprintf(text, size, "Install locale %s to use these formats.",
                     regional_profiles[index].locale);
            return;
        }
        if (field == REG_TIME) {
            struct tm example = { .tm_year = 126, .tm_mon = 11, .tm_mday = 31,
                                  .tm_hour = 21, .tm_min = 30 };
            strftime_l(date, sizeof(date), "%x %X", &example, locale);
        } else if (field == REG_NUMERIC) {
            snprintf(number, sizeof(number), "1234%s56",
                     nl_langinfo_l(RADIXCHAR, locale));
        } else {
            snprintf(currency, sizeof(currency), "%s1234%s56",
                     nl_langinfo_l(INT_CURR_SYMBOL, locale),
                     nl_langinfo_l(MON_DECIMAL_POINT, locale));
        }
        freelocale(locale);
    }
    snprintf(text, size, "%s   |   %s   |   %s", date, number, currency);
}

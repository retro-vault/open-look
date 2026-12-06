/* regional.h: shared, per-user keyboard and regional preferences. */
#ifndef OPENLOOK_REGIONAL_H
#define OPENLOOK_REGIONAL_H

#include <stddef.h>

enum { REG_KEYBOARD, REG_TIME, REG_NUMERIC, REG_CURRENCY, REG_COUNT };
typedef struct {
    const char *id;
    const char *label;
    const char *layout;
    const char *locale;
} Regional_profile;
enum { REG_TIMEZONE_SIZE = 128 };
typedef struct {
    int choice[REG_COUNT];
    char timezone[REG_TIMEZONE_SIZE]; /* Empty means inherit the session TZ. */
} Regional_settings;

extern const Regional_profile regional_profiles[];
extern const size_t regional_profile_count;
extern const char *const regional_keys[REG_COUNT];
extern const char *const regional_timezones[];
extern const size_t regional_timezone_count;

/* Accept an empty/inherited timezone or an installed IANA zoneinfo name.
 * Return 0 on success, -1 with a caller-owned error message otherwise. */
int regional_timezone_validate(const char *zone, char *error, size_t size);
/* Set TZ and call tzset for an explicit valid zone; empty preserves inherited
 * settings. Return 0 on success, -1 with an error otherwise. */
int regional_timezone_environment(const char *zone, char *error, size_t size);
/* Format the current time in a selected zone, restoring the process TZ after
 * previewing. For the single-threaded Properties UI; errors appear in text. */
void regional_timezone_preview(const char *zone, char *text, size_t size);

/* Return a profile index, or -1 for an unknown identifier. */
int regional_profile(const char *id);
/* Read preferences, defaulting to inherited settings if absent. Return 0 on
 * success; errors leave defaults intact and populate the caller's buffer. */
int regional_load(Regional_settings *settings, char *error, size_t size);
/* Validate indices and installed format locales without changing process locale. */
int regional_validate(const Regional_settings *settings, char *error, size_t size);
/* Atomically save preferences under XDG_CONFIG_HOME (or HOME/.config). */
int regional_save(const Regional_settings *settings, char *error, size_t size);
/* Apply a selected XKB layout to DISPLAY, preserving model and XKB options.
 * Inherited layout is a no-op. Return 0 on success, -1 on failure. */
int regional_keyboard(const Regional_settings *settings, char *error, size_t size);
/* Export valid selected LC_* and TZ values for subsequently exec'd children. Missing
 * locales are reported and skipped. Does not change LANG or LC_CTYPE. */
void regional_environment(const Regional_settings *settings);
/* Produce an ASCII preview of selected regional conventions. */
void regional_preview(const Regional_settings *settings, char *text, size_t size);

#endif

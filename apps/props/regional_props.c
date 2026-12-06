/* regional_props.c: independent keyboard and regional choices, English UI. */
#include "props.h"
#include "regional_props.h"
#include "regional.h"

#include <stdio.h>
#include <string.h>

static Panel_item choices[REG_COUNT];
static Panel_item preview, status_line, timezone_choice, timezone_custom;
static Panel_item timezone_preview;
static Regional_settings saved, pending;
static int factory_active;

static Regional_settings
read_choices(void)
{
    Regional_settings settings = {0};
    for (int field = 0; field < REG_COUNT; ++field)
        settings.choice[field] = (int)xv_get(choices[field], PANEL_VALUE);
    int zone = (int)xv_get(timezone_choice, PANEL_VALUE);
    const char *name = (size_t)zone < regional_timezone_count ?
        regional_timezones[zone] : (char *)xv_get(timezone_custom, PANEL_VALUE);
    snprintf(settings.timezone, sizeof(settings.timezone), "%s", name);
    return settings;
}

static void
refresh_preview(void)
{
    char text[256];
    Regional_settings settings = read_choices();
    regional_preview(&settings, text, sizeof(text));
    xv_set(preview, PANEL_LABEL_STRING, text, NULL);
    regional_timezone_preview(settings.timezone, text, sizeof(text));
    xv_set(timezone_preview, PANEL_LABEL_STRING, text, NULL);
    xv_set(timezone_custom, PANEL_INACTIVE,
        (size_t)xv_get(timezone_choice, PANEL_VALUE) < regional_timezone_count,
        NULL);
}

static void
choice_changed(Panel_item item, int value, Event *event)
{
    (void)item;
    (void)value;
    (void)event;
    refresh_preview();
    xv_set(status_line, PANEL_LABEL_STRING, "Changes not applied.", NULL);
}

static Panel_setting
timezone_text_changed(Panel_item item, Event *event)
{
    choice_changed(item, 0, event);
    return panel_text_notify(item, event);
}

static void
show_choices(const Regional_settings *settings)
{
    for (int field = 0; field < REG_COUNT; ++field)
        xv_set(choices[field], PANEL_VALUE, settings->choice[field], NULL);
    size_t zone;
    for (zone = 0; zone < regional_timezone_count; ++zone)
        if (strcmp(settings->timezone, regional_timezones[zone]) == 0)
            break;
    xv_set(timezone_choice, PANEL_VALUE, (int)zone, NULL);
    xv_set(timezone_custom, PANEL_VALUE,
           zone == regional_timezone_count ? settings->timezone : "", NULL);
    refresh_preview();
}

void
reset_localization(void)
{
    char error[256] = "";
    int result = regional_load(&saved, error, sizeof(error));
    factory_active = 0;
    show_choices(&saved);
    xv_set(status_line, PANEL_LABEL_STRING,
           result < 0 ? error : "Keyboard applies now; formats and timezone apply next login.",
           NULL);
}

void
apply_localization(void)
{
    char error[256];
    Regional_settings settings = read_choices();
    refresh_preview();
    int keyboard_changed = settings.choice[REG_KEYBOARD] !=
                           saved.choice[REG_KEYBOARD];

    if (regional_validate(&settings, error, sizeof(error)) < 0 ||
        regional_keyboard(&settings, error, sizeof(error)) < 0) {
        xv_set(status_line, PANEL_LABEL_STRING, error, NULL);
        return;
    }
    if (regional_save(&settings, error, sizeof(error)) < 0) {
        xv_set(status_line, PANEL_LABEL_STRING, error, NULL);
        fprintf(stderr, "props: %s Keyboard changes may already be active.\n",
                error);
        return;
    }
    saved = settings;
    pending = settings;
    xv_set(status_line, PANEL_LABEL_STRING,
           keyboard_changed && settings.choice[REG_KEYBOARD] == 0 ?
           "Saved. System keyboard settings resume at the next X session." :
           "Saved. Formats and timezone apply at the next desktop start.",
           NULL);
}

void
localization_factory(int factory)
{
    Regional_settings inherited = {0};
    if (factory && !factory_active) {
        pending = read_choices();
        show_choices(&inherited);
    } else if (!factory && factory_active) {
        show_choices(&pending);
    }
    factory_active = factory;
}

void
create_localization_panel(void)
{
    Panel panel = panel_group[LOCALIZATION_PANEL + color];
    const char *labels[REG_COUNT] = {
        "Keyboard:", "Date and time:", "Numbers:", "Currency:"
    };

    for (int field = 0; field < REG_COUNT; ++field) {
        choices[field] = xv_create(panel, PANEL_CHOICE,
            PANEL_LABEL_STRING, labels[field],
            PANEL_DISPLAY_LEVEL, PANEL_CURRENT,
            PANEL_LAYOUT, PANEL_HORIZONTAL,
            PANEL_CHOICE_NCOLS, 1,
            PANEL_VALUE_X, 165,
            PANEL_NEXT_ROW, -1,
            PANEL_NOTIFY_PROC, choice_changed, NULL);
        for (size_t index = 0; index < regional_profile_count; ++index)
            xv_set(choices[field], PANEL_CHOICE_STRING, (int)index,
                   regional_profiles[index].label, NULL);
    }
    timezone_choice = xv_create(panel, PANEL_CHOICE,
        PANEL_LABEL_STRING, "Timezone:", PANEL_DISPLAY_LEVEL, PANEL_CURRENT,
        PANEL_LAYOUT, PANEL_HORIZONTAL, PANEL_CHOICE_NCOLS, 1,
        PANEL_VALUE_X, 165, PANEL_NEXT_ROW, -1,
        PANEL_NOTIFY_PROC, choice_changed, NULL);
    for (size_t zone = 0; zone < regional_timezone_count; ++zone)
        xv_set(timezone_choice, PANEL_CHOICE_STRING, (int)zone,
            zone ? regional_timezones[zone] : "Use system settings", NULL);
    xv_set(timezone_choice, PANEL_CHOICE_STRING, (int)regional_timezone_count,
           "Other (IANA name)", NULL);
    timezone_custom = xv_create(panel, PANEL_TEXT,
        PANEL_LABEL_STRING, "Other timezone:", PANEL_VALUE_X, 165,
        PANEL_NEXT_ROW, -1, PANEL_VALUE_DISPLAY_LENGTH, 32,
        PANEL_VALUE_STORED_LENGTH, REG_TIMEZONE_SIZE - 1,
        PANEL_NOTIFY_PROC, timezone_text_changed, NULL);
    timezone_preview = xv_create(panel, PANEL_MESSAGE, PANEL_NEXT_ROW, -1,
        PANEL_LABEL_STRING, " ", NULL);
    xv_create(panel, PANEL_MESSAGE, PANEL_NEXT_ROW, -1,
              PANEL_LABEL_STRING, "Examples: date/time | number | currency code",
              NULL);
    preview = xv_create(panel, PANEL_MESSAGE, PANEL_NEXT_ROW, -1,
                        PANEL_LABEL_STRING, " ", NULL);
    status_line = xv_create(panel, PANEL_MESSAGE, PANEL_NEXT_ROW, -1,
                            PANEL_LABEL_STRING, " ",
                            PANEL_LABEL_WIDTH, 700, NULL);
    xv_create(panel, PANEL_MESSAGE, PANEL_NEXT_ROW, -1,
              PANEL_LABEL_STRING,
              "Available text characters depend on the application.",
              NULL);
    reset_localization();
    xv_set(panel, XV_WIDTH, 720, NULL);
}

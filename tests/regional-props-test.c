/* Exercise real preference controls, persistence, reset, and server keymaps. */
#undef NDEBUG
#include <assert.h>
#include <X11/XKBlib.h>
#include "../apps/props/regional_props.c"

int color;
Panel panel_group[TOTAL_PANELS + 1];

static void
check_key(Display *display, const char *name, int level, const char *symbol)
{
    XkbDescPtr keyboard = XkbGetKeyboard(display, XkbAllComponentsMask,
                                         XkbUseCoreKbd);
    int found = 0;
    assert(keyboard && keyboard->names && keyboard->names->keys);
    for (int code = keyboard->min_key_code; code <= keyboard->max_key_code; ++code)
        if (memcmp(keyboard->names->keys[code].name, name, 4) == 0) {
            assert(XkbKeycodeToKeysym(display, (KeyCode)code, 0, level) ==
                   XStringToKeysym(symbol));
            found = 1;
            break;
        }
    XkbFreeKeyboard(keyboard, XkbAllComponentsMask, True);
    assert(found);
}

int
main(int argc, char **argv)
{
    const char *names[] = { "AE03", "AE03", "AD06", "AD01", "AC10",
                            "AC10", "AC10" };
    const char *symbols[] = { "numbersign", "sterling", "z", "a", "ograve",
                              "ntilde", "ccaron" };
    char error[256];
    Regional_settings loaded;
    Frame window;
    Display *display;

    xv_init(XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
    window = xv_create(NULL, FRAME, NULL);
    display = (Display *)xv_get(window, XV_DISPLAY);
    panel_group[LOCALIZATION_PANEL] = xv_create(window, PANEL, NULL);
    create_localization_panel();
    for (int profile = 1; profile <= 7; ++profile) {
        for (int field = 0; field < REG_COUNT; ++field)
            xv_set(choices[field], PANEL_VALUE, profile, NULL);
        apply_localization();
        assert(regional_load(&loaded, error, sizeof(error)) == 0);
        for (int field = 0; field < REG_COUNT; ++field)
            assert(loaded.choice[field] == profile);
        /* Use a fresh X connection, as this test does not dispatch map events. */
        Display *probe = XOpenDisplay(DisplayString(display));
        assert(probe);
        check_key(probe, names[profile - 1], profile <= 2 ? 1 : 0,
                  symbols[profile - 1]);
        XCloseDisplay(probe);
        printf("%s: saved UI choices and physical keyboard mapping passed\n",
               regional_profiles[profile].label);
    }
    xv_set(choices[REG_KEYBOARD], PANEL_VALUE, 1, NULL);
    reset_localization();
    assert((int)xv_get(choices[REG_KEYBOARD], PANEL_VALUE) == 7);
    xv_set(choices[REG_KEYBOARD], PANEL_VALUE, 2, NULL);
    localization_factory(1);
    assert((int)xv_get(choices[REG_KEYBOARD], PANEL_VALUE) == 0);
    localization_factory(0);
    assert((int)xv_get(choices[REG_KEYBOARD], PANEL_VALUE) == 2);
    reset_localization();
    const char *old_zone = getenv("TZ");
    char *original_zone = old_zone ? strdup(old_zone) : NULL;
    for (size_t zone = 0; zone < regional_timezone_count; ++zone) {
        xv_set(timezone_choice, PANEL_VALUE, (int)zone, NULL);
        choice_changed(timezone_choice, (int)zone, NULL);
        assert((int)xv_get(timezone_custom, PANEL_INACTIVE));
        apply_localization();
        assert(regional_load(&loaded, error, sizeof(error)) == 0);
        assert(strcmp(loaded.timezone, regional_timezones[zone]) == 0);
        assert(original_zone ? getenv("TZ") && !strcmp(getenv("TZ"), original_zone) :
                               getenv("TZ") == NULL);
    }
    free(original_zone);
    xv_set(timezone_choice, PANEL_VALUE, (int)regional_timezone_count, NULL);
    xv_set(timezone_custom, PANEL_VALUE, "Asia/Tokyo", NULL);
    choice_changed(timezone_choice, (int)regional_timezone_count, NULL);
    assert(!(int)xv_get(timezone_custom, PANEL_INACTIVE));
    apply_localization();
    assert(regional_load(&loaded, error, sizeof(error)) == 0);
    assert(strcmp(loaded.timezone, "Asia/Tokyo") == 0);
    xv_set(timezone_custom, PANEL_VALUE, "../../etc/passwd", NULL);
    apply_localization();
    assert(regional_load(&loaded, error, sizeof(error)) == 0);
    assert(strcmp(loaded.timezone, "Asia/Tokyo") == 0);
    reset_localization();
    assert(strcmp((char *)xv_get(timezone_custom, PANEL_VALUE), "Asia/Tokyo") == 0);
    localization_factory(1);
    assert((int)xv_get(timezone_choice, PANEL_VALUE) == 0);
    localization_factory(0);
    assert((size_t)xv_get(timezone_choice, PANEL_VALUE) == regional_timezone_count);
    assert(strcmp((char *)xv_get(timezone_custom, PANEL_VALUE), "Asia/Tokyo") == 0);
    puts("Timezone presets, custom zone, preview isolation, validation and Reset/defaults passed");
    xv_destroy(window);
    return 0;
}

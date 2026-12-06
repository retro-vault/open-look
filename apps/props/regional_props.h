/* regional_props.h: Linux keyboard and format controls for Workspace Properties. */
#ifndef OPENLOOK_REGIONAL_PROPS_H
#define OPENLOOK_REGIONAL_PROPS_H
/* Build controls in the existing Localization panel. */
void create_localization_panel(void);
/* Reload saved settings, discarding pending edits without changing the system. */
void reset_localization(void);
/* Validate, apply keyboard changes, and persist the selected preferences. */
void apply_localization(void);
/* Switch between inherited defaults and the pending user selection. */
void localization_factory(int factory);
#endif

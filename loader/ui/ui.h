/* ui.h: pages of settings inside the game's own options screen (main menu -> Options -> Enhancements, and the gear in a running game).
 *
 *   static const om_choice filters[] = { { "sharp", "sharp" }, { "smooth", "smooth" }, { 0 } };
 *   static const om_row rows[] = {
 *       { OM_CHOICE, "Scaling", "How the picture is enlarged.", "display", "filter", "sharp", .choices = filters, .flags = OM_PREVIEW },
 *       { OM_SWITCH, "Vertical sync", "No tearing.", "display", "vsync", "on" },
 *   };
 *   static const om_page page = { "Display", rows, 2 };
 *   om_ui_add_page(&page);
 *
 * Texts are in the game's character set (Windows-1252).  Pages and rows are not copied: they have to stay where they are. */
#ifndef OM_UI_H
#define OM_UI_H
#include "om.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { OM_SWITCH,                       /* "off" / "on" */
       OM_CHOICE,                       /* one of `choices` */
       OM_NUMBER,                       /* min..max in steps, with - and + */
       OM_SLIDER,                       /* the same with a slider; the number stands behind the label */
       OM_ACTION };                     /* a button with the name `def`; `changed` is called at once with "" */
enum { OM_RESTART = 1,                  /* works after a restart: a changed value is marked so */
       OM_PREVIEW = 2 };                /* acts while the page is open; Cancel sets the old value again */

typedef struct om_choice { const char *value, *name; } om_choice;       /* what settings.ini says, what the player reads; the list ends with { 0 } */
typedef struct om_row {
    int kind;
    const char *label, *help;           /* help: a sentence or two, there is room for two lines */
    const char *section, *key, *def;    /* in settings.ini; def = the value of a missing key */
    double min, max, step;
    const char *unit;                   /* behind a number, with its space: " %"; NULL = nothing */
    const om_choice *choices;
    int flags;
    void (*changed)(const struct om_row *row, const char *value);       /* after om_set: at once with OM_PREVIEW, else on OK */
    int (*off)(const struct om_row *row);                               /* 1 = greyed out now; asks om_ui_value for other rows */
    void *user;
} om_row;
typedef struct om_page { const char *title; const om_row *rows; int n; } om_page;

void om_ui_add_page(const om_page *page);               /* any time on the game's thread, but not while the page is open */
/* For a part that can take a new value while the game runs: called for every row of `section` after om_set.  1 = it acts already, so the row needs no
 * "after restart" (OM_RESTART); 0 = not for me, or only the next start will tell. */
void om_ui_listen(const char *section, int (*fn)(const char *key, const char *value));
const char *om_ui_value(const char *section, const char *key);          /* what the open page shows, also before OK; else what is set; NULL = no such row */
void om_ui_init(void);
void om_ui_pages(void);                                 /* pages.c: the loader's own */

#ifdef __cplusplus
}
#endif
#endif

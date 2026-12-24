/* pages.c: the loader's own pages.  They only write settings.ini; who reads a key and can act at once says so with om_ui_listen. */
#include "ui.h"

#define DISPLAY(kind, label, key, def, help, ...) { kind, label, help, "display", key, def, .flags = OM_RESTART | OM_PREVIEW, ##__VA_ARGS__ }
static const om_choice mode[] = { { "borderless", "full screen" }, { "window", "window" }, { 0 } };
static const om_choice filter[] = { { "sharp", "sharp" }, { "integer", "whole steps" }, { "smooth", "smooth" }, { 0 } };
static const om_choice pointer[] = { { "system", "system" }, { "game", "game" }, { 0 } };
static const om_choice scroll[] = { { "smooth", "smooth" }, { "original", "in steps (original)" }, { 0 } };
static const om_choice renderer[] = { { "original", "original" }, { "auto", "sharp (graphics card)" }, { 0 } };
static const om_choice pictures[] = { { "original", "as in 2003" }, { "fine", "fine" }, { 0 } };
static const om_choice fps[] = { { "50", "50 (original)" }, { "60", "60" }, { "120", "120" }, { "144", "144" }, { "auto", "as the monitor" }, { 0 } };
extern om_choice dp_sizes[], dp_interfaces[];           /* display/size.c: named after the monitor of the moment */
int dp_size_fixed(const om_row *r);
static int without_card(const om_row *r) { (void)r; return !lstrcmpiA(om_get("display", "driver", "d3d11"), "gdi"); }
static int no_zoom(const om_row *r) { return without_card(r) || !lstrcmpiA(om_ui_value("display", "renderer"), "original") || !lstrcmpiA(om_ui_value("display", "scroll"), "original"); }
static int no_pictures(const om_row *r) { return without_card(r) || !lstrcmpiA(om_ui_value("display", "renderer"), "original") || !lstrcmpiA(om_ui_value("display", "filter"), "smooth"); }
static const om_row display[] = {
    DISPLAY(OM_CHOICE, "Picture", "mode", "borderless", "Full screen without changing the monitor's mode, so Alt+Tab is instant, or a window of any size.", .choices = mode),
    DISPLAY(OM_CHOICE, "Screen size", "size", "auto", "How large the running game is, if its own resolution (Options, page 1) is the largest one.", .choices = dp_sizes),
    DISPLAY(OM_CHOICE, "Interface size", "interface", "auto", "Larger: texts and buttons are easier to read, and less of the town and the sea is in view.", .choices = dp_interfaces, .off = dp_size_fixed),
    DISPLAY(OM_CHOICE, "Scaling", "filter", "sharp", "How the picture is enlarged. Whole steps keeps every pixel square and may leave a black border.", .choices = filter),
    DISPLAY(OM_CHOICE, "Letters", "renderer", "auto", "Sharp: where the picture is enlarged, the graphics card draws it with finer letters.", .choices = renderer, .off = without_card),
    DISPLAY(OM_CHOICE, "Pictures", "pictures", "fine", "Fine: where the picture is enlarged or zoomed, houses, ships, people and the ground have clean lines instead of squares. They become finer a few seconds after they come into view. Needs a quick graphics card and sharp letters.", .choices = pictures, .off = no_pictures),
    DISPLAY(OM_CHOICE, "Frames per second", "fps", "auto", "How often a new picture is drawn. The game itself keeps its original pace.", .choices = fps),
    DISPLAY(OM_CHOICE, "Town scrolling", "scroll", "smooth", "Smooth: the town glides pixel by pixel. In steps: it jumps from cell to cell, as in 2003.", .choices = scroll),
    DISPLAY(OM_SWITCH, "Zoom with the wheel", "zoom", "on", "The mouse wheel brings the town or the sea map closer or shows more of it. Home or a click with the wheel goes back. Needs a graphics card, sharp letters and smooth scrolling.", .off = no_zoom),
    DISPLAY(OM_SWITCH, "Vertical sync", "vsync", "on", "Shows whole pictures only, without tearing."),
    DISPLAY(OM_CHOICE, "Mouse pointer", "pointer", "system", "Who draws the quill: the system, so that it follows the hand at once, or the game, as in the original.", .choices = pointer),
    DISPLAY(OM_SWITCH, "Keep mouse inside", "confine", "on", "The mouse cannot leave the picture while you play. Alt+Tab sets it free."),
};
static const om_page display_page = { "Display", display, sizeof display / sizeof *display };

/* [dev] ui-test = on: a row of every kind and in every state, to look at */
static int when_a(const om_row *r) { (void)r; return !lstrcmpiA(om_ui_value("dev", "a"), "off"); }
static void pressed(const om_row *r, const char *v) { om_log("ui-test: %s = \"%s\"", r->label, v); }
#define TEST(kind, label, key, def, ...) { kind, label, "A sentence about this row that is long enough for a second line, because nobody can say everything about " label " in one line.", "dev", key, def, .changed = pressed, ##__VA_ARGS__ }
static const om_row test[] = {
    TEST(OM_SWITCH, "Rows below", "a", "on", .flags = OM_PREVIEW),
    TEST(OM_CHOICE, "A choice", "b", "window", .choices = mode, .off = when_a),
    TEST(OM_NUMBER, "A number", "c", "1.5", .min = 0, .max = 3, .step = 0.5, .unit = " x", .off = when_a),
    TEST(OM_SLIDER, "A slider", "d", "40", .max = 100, .step = 5, .unit = " %", .off = when_a, .flags = OM_PREVIEW),
    TEST(OM_ACTION, "An action", "e", "Do it", .off = when_a),
    TEST(OM_SLIDER, "Another slider", "f", "3", .min = 1, .max = 8, .step = 1),
    TEST(OM_SWITCH, "A label that is much longer than there is room for it", "g", "off", .flags = OM_RESTART),
    TEST(OM_SWITCH, "A label that is far, far longer than there could ever be room for it", "h", "off"),
    TEST(OM_NUMBER, "With a long unit", "i", "5", .max = 50, .step = 5, .unit = " hundredweights of herring"),
    TEST(OM_ACTION, "One more action", "j", "And this"),
    TEST(OM_CHOICE, "The eleventh", "k", "smooth", .choices = filter, .flags = OM_RESTART),
    TEST(OM_SWITCH, "The twelfth", "l", "off"),
    TEST(OM_SLIDER, "The thirteenth", "m", "0", .max = 10, .step = 1),
};
static const om_page test_page = { "Test", test, sizeof test / sizeof *test };

void om_ui_pages(void)
{
    om_ui_add_page(&display_page);
    if (om_get_int("dev", "ui-test", 0)) om_ui_add_page(&test_page);
}

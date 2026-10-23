/* rh_gdi.c — GDI handle numbering (placeholder).
 *
 * OpenSummoners found GDI object handles (fonts / brushes / pens) kept in retail's heap — numbered by
 * the session, so different every run — and faked them (its rh_gdi.c). Patrician 3 has not shown
 * that yet: the determinism gate (rhost.py det) lists any such slot. Until it does, handles pass
 * through and rh_gdi_real() is the identity (rh_display.c translates through it already). */
#include "rhost.h"

void rh_gdi_install(void) { }
void *rh_gdi_real(void *h) { return h; }
void rh_gdi_stats(char *b, int n) { snprintf(b, n, "gdi=real"); }

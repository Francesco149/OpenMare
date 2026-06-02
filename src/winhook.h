/*
 * winhook.h — in-process override of the GOG ddraw.dll wrapper so the
 * drop-in renders in a true 1:1 client-sized window instead of the
 * wrapper's forced borderless-desktop popup.
 *
 * This is the no-Frida port of the recipe proven in
 * tools/analyze/force_windowed.py (see docs/findings/gog-ddraw-wrapper.md):
 * the wrapper, during sgl_InitScreen, (a) restyles+resizes the game window
 * to a desktop-size WS_POPUP via user32!SetWindowLongA/SetWindowPos, and
 * (b) creates a desktop-size D3D9 swapchain via d3d9!Direct3DCreate9 ->
 * IDirect3D9::CreateDevice.  We IAT-patch ddraw.dll's imports of those
 * three functions and rewrite the args in flight:
 *   - SetWindowLongA(GWL_STYLE, WS_POPUP) -> WS_CAPTION|WS_SYSMENU|WS_VISIBLE
 *   - SetWindowPos(.., ~desktop ..)       -> client-sized window, centered
 *   - CreateDevice / Device::Reset present-params BackBufferWidth/Height
 *     -> client size (Windowed already 1)
 *
 * Because we patch ddraw.dll's *own* IAT, only the wrapper's calls are
 * affected — our own window/D3D calls (we make none directly) are not.
 */
#ifndef OPENMARE_WINHOOK_H
#define OPENMARE_WINHOOK_H

/* Variadic logger compatible with main.c's log_line. */
typedef void (*winhook_log_fn)(const char *fmt, ...);

/*
 * Install the windowed override against the already-loaded GOG ddraw.dll
 * wrapper.  Call AFTER the SGL DLL (and thus its ddraw.dll dependency) is
 * loaded but BEFORE sgl_InitScreen runs.  `client_w`/`client_h` is the
 * desired client area (e.g. 800x600).  `log` may be NULL.
 *
 * When `hide` is nonzero, the wrapper is also prevented from making the
 * game window visible: we drop WS_VISIBLE from the style rewrite, strip
 * SWP_SHOWWINDOW from its SetWindowPos calls, and force every
 * ddraw.dll!ShowWindow to SW_HIDE.  This is what makes `--hide-window`
 * actually keep the window off-screen for headless harness runs — the
 * port skipping its own ShowWindow isn't enough, because the wrapper's
 * D3D9 windowed device-creation path re-shows it.
 *
 * Returns 1 if all required import hooks were applied, 0 otherwise (logs
 * the per-import result either way).  Safe to call once; idempotent guards
 * protect the vtable patches.
 */
int winhook_install_ddraw_windowed(int client_w, int client_h, int hide,
                                   winhook_log_fn log);

#endif /* OPENMARE_WINHOOK_H */

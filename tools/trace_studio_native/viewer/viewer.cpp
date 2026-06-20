// OpenMare native Trace Studio — viewer (stage 1: single-core scrubber).
//
// Dear ImGui + Win32 + Direct3D9 (cross-built 32-bit so the process matches the
// real 32-bit SGL renderer the replay core loads). The d3d9 device hosts the UI;
// an in-process SGL replay core (replay_core, reusing src/sgl.c + winhook.c)
// reconstructs kept frames on demand (~1-3 ms, resident) into a d3d9 texture that
// ImGui shows as the scrub panel. NO PNG bake: the container is the only artifact.
//
//   viewer.exe <container> --gamedir <winpath> [--dll ddraw_Dll_orig.dll]
//   viewer.exe --shot out.bmp <container> --gamedir <winpath>   (headless self-verify)
//
// Stage 2 adds the retail core (a subprocess, since SGL uses DLL globals two
// in-process cores would fight) + the diff ribbon, mirroring openrecet's viewer.
// Build: nix develop --command make -C tools/trace_studio_native/viewer
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx9.h"
#include "replay_core.h"
#include <d3d9.h>
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static LPDIRECT3D9       g_d3d = nullptr;
static LPDIRECT3DDEVICE9 g_dev = nullptr;
static D3DPRESENT_PARAMETERS g_pp;
static OmReplay *g_core = nullptr;
static LPDIRECT3DTEXTURE9 g_tex = nullptr;
static int g_w = 0, g_h = 0, g_cur = 0, g_n = 0;
static const char *g_container = "";
static char g_err[256] = {0};   // last fatal error, shown in a MessageBox (no console)

static bool create_device(HWND hwnd, UINT W, UINT H)
{
    g_d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!g_d3d) return false;
    ZeroMemory(&g_pp, sizeof(g_pp));
    g_pp.Windowed = TRUE;
    g_pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    g_pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    g_pp.BackBufferWidth = W; g_pp.BackBufferHeight = H;
    g_pp.EnableAutoDepthStencil = TRUE;
    g_pp.AutoDepthStencilFormat = D3DFMT_D16;
    g_pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    return SUCCEEDED(g_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
            D3DCREATE_HARDWARE_VERTEXPROCESSING, &g_pp, &g_dev));
}

static void upload(LPDIRECT3DTEXTURE9 tex, const uint8_t *bgra)
{
    if (!tex || !bgra) return;
    D3DLOCKED_RECT lr;
    if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0))) {
        for (int r = 0; r < g_h; r++)
            memcpy((uint8_t *)lr.pBits + (size_t)r * lr.Pitch, bgra + (size_t)r * g_w * 4, (size_t)g_w * 4);
        tex->UnlockRect(0);
    }
}

static void show_column(int i)
{
    if (i < 0) i = 0; if (i >= g_n) i = g_n - 1;
    g_cur = i;
    const uint8_t *px = omreplay_render(g_core, i);
    if (px) upload(g_tex, px);
}

static bool open_core(const char *dll)
{
    char err[160] = {0};
    g_core = omreplay_open(g_container, dll, err, sizeof err);
    if (!g_core) {
        snprintf(g_err, sizeof g_err, "omreplay_open(%s):\n%s", g_container, err);
        fprintf(stderr, "%s\n", g_err); return false;
    }
    g_n = omreplay_count(g_core);
    g_w = omreplay_width(g_core); g_h = omreplay_height(g_core);
    g_dev->CreateTexture(g_w, g_h, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &g_tex, nullptr);
    show_column(0);
    fprintf(stderr, "viewer: %d frames, %dx%d\n", g_n, g_w, g_h);
    return true;
}

static void seek(int i) { if (i < 0) i = 0; if (i >= g_n) i = g_n - 1; if (i != g_cur) show_column(i); }

static void draw_ui()
{
    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize, ImGuiCond_Always);
    ImGui::Begin("##om", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (!g_core) { ImGui::Text("Loading %s …", g_container); ImGui::End(); return; }

    ImGui::TextColored(ImVec4(0.42f, 0.71f, 1.0f, 1.0f), "OpenMare trace studio");
    ImGui::SameLine(); ImGui::Text("· %s · %dx%d · %d frames · %.0f fps",
                                   g_container, g_w, g_h, g_n, ImGui::GetIO().Framerate);

    if (ImGui::Button("|<")) seek(0);
    ImGui::SameLine(); if (ImGui::Button("<")) seek(g_cur - 1);
    int sel = g_cur; ImGui::SameLine(); ImGui::SetNextItemWidth(-220);
    if (ImGui::SliderInt("##scrub", &sel, 0, g_n - 1)) seek(sel);
    ImGui::SameLine(); if (ImGui::Button(">")) seek(g_cur + 1);
    ImGui::SameLine(); if (ImGui::Button(">|")) seek(g_n - 1);
    ImGui::SameLine(); ImGui::Text("frame %d/%d · draws %d", g_cur, g_n - 1, omreplay_draws(g_core, g_cur));

    float avail = ImGui::GetContentRegionAvail().x;
    float pw = avail, ph = pw * g_h / g_w;
    float maxh = ImGui::GetContentRegionAvail().y - 8;
    if (ph > maxh) { ph = maxh; pw = ph * g_w / g_h; }
    ImGui::Image((ImTextureID)(intptr_t)g_tex, ImVec2(pw, ph));
    ImGui::End();
}

static void imgui_init(HWND hwnd)
{
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(hwnd); ImGui_ImplDX9_Init(g_dev);
}
static void begin_frame() { ImGui_ImplDX9_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame(); }
static void end_frame()
{
    ImGui::EndFrame(); ImGui::Render();
    g_dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    g_dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, D3DCOLOR_XRGB(16, 18, 22), 1.0f, 0);
    if (SUCCEEDED(g_dev->BeginScene())) { ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData()); g_dev->EndScene(); }
}

static bool save_bmp(const char *path, const uint8_t *bgra, int W, int H, int pitch)
{
    FILE *f = fopen(path, "wb"); if (!f) return false;
    const uint32_t img = (uint32_t)W * H * 4, off = 14 + 40;
    uint8_t hdr[54] = {0};
    hdr[0]='B'; hdr[1]='M'; *(uint32_t*)&hdr[2]=off+img; *(uint32_t*)&hdr[10]=off;
    *(uint32_t*)&hdr[14]=40; *(int32_t*)&hdr[18]=W; *(int32_t*)&hdr[22]=H;
    *(uint16_t*)&hdr[26]=1; *(uint16_t*)&hdr[28]=32; *(uint32_t*)&hdr[34]=img;
    fwrite(hdr, 1, 54, f);
    for (int r = H - 1; r >= 0; r--) fwrite(bgra + (size_t)r * pitch, 1, (size_t)W * 4, f);
    fclose(f); return true;
}

static void shutdown_all()
{
    if (g_core) omreplay_close(g_core);
    if (g_tex) g_tex->Release();
    ImGui_ImplDX9_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    if (g_dev) g_dev->Release();
    if (g_d3d) g_d3d->Release();
}

static int do_shot(const char *out, const char *dll, int col)
{
    WNDCLASSEXA wc = {sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "omviewer_shot"; RegisterClassExA(&wc);
    HWND hwnd = CreateWindowA(wc.lpszClassName, "om", WS_OVERLAPPEDWINDOW, 0, 0, 1400, 1000, nullptr, nullptr, wc.hInstance, nullptr);
    if (!create_device(hwnd, 1400, 1000)) { fprintf(stderr, "CreateDevice failed\n"); return 2; }
    imgui_init(hwnd);
    if (!open_core(dll)) return 2;
    if (col > 0) seek(col);
    begin_frame(); draw_ui(); end_frame();
    IDirect3DSurface9 *bb = nullptr, *sys = nullptr; int rc = 2;
    if (SUCCEEDED(g_dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb
     && SUCCEEDED(g_dev->CreateOffscreenPlainSurface(1400, 1000, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, nullptr)) && sys
     && SUCCEEDED(g_dev->GetRenderTargetData(bb, sys))) {
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
            rc = save_bmp(out, (const uint8_t *)lr.pBits, 1400, 1000, lr.Pitch) ? 0 : 2;
            sys->UnlockRect();
        }
    }
    if (sys) sys->Release(); if (bb) bb->Release();
    shutdown_all(); DestroyWindow(hwnd);
    fprintf(stderr, rc == 0 ? "shot -> %s\n" : "shot FAILED\n", out);
    return rc;
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static LRESULT WINAPI WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (ImGui_ImplWin32_WndProcHandler(h, msg, wp, lp)) return true;
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (msg == WM_SIZE && g_dev && wp != SIZE_MINIMIZED) {
        g_pp.BackBufferWidth = LOWORD(lp); g_pp.BackBufferHeight = HIWORD(lp);
        ImGui_ImplDX9_InvalidateDeviceObjects(); g_dev->Reset(&g_pp); ImGui_ImplDX9_CreateDeviceObjects();
        return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

static void handle_keys()
{
    if (!g_core || ImGui::IsAnyItemActive()) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Comma)) seek(g_cur - 1);
    if (ImGui::IsKeyPressed(ImGuiKey_Period)) seek(g_cur + 1);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) seek(g_cur - 10);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) seek(g_cur + 10);
    if (ImGui::IsKeyPressed(ImGuiKey_Home)) seek(0);
    if (ImGui::IsKeyPressed(ImGuiKey_End)) seek(g_n - 1);
}

static int do_interactive(const char *dll)
{
    WNDCLASSEXA wc = {sizeof(wc)};
    wc.style = CS_CLASSDC; wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "omviewer"; RegisterClassExA(&wc);
    HWND hwnd = CreateWindowA(wc.lpszClassName, "OpenMare trace studio", WS_OVERLAPPEDWINDOW,
                              60, 40, 1400, 1040, nullptr, nullptr, wc.hInstance, nullptr);
    RECT crc; GetClientRect(hwnd, &crc);
    UINT cw = crc.right - crc.left, ch = crc.bottom - crc.top;
    if (!create_device(hwnd, cw ? cw : 1400, ch ? ch : 1000)) {
        MessageBoxA(nullptr, "Direct3D9 device creation failed.", "OpenMare Trace Studio", MB_ICONERROR);
        return 2;
    }
    imgui_init(hwnd);
    // Show the window NOW — BEFORE open_core. open_core brings up the in-process SGL
    // via the ddraw winhook in HIDE mode (winhook_install_ddraw_windowed(..,hide=1)),
    // whose ShowWindow override then SWALLOWS any later ShowWindow on our window — it
    // stays WS_VISIBLE-less while the render loop spins (the "CPU revs, no window"
    // bug). Showing here, before the winhook is installed, escapes the override; a
    // painted placeholder frame gives the user an immediate window (the core bring-up
    // below then freezes the UI for ~1 s with no message pump). SW_SHOWNORMAL (not
    // SW_SHOWDEFAULT) so a minimized launch from the shortcut's cmd isn't inherited.
    ShowWindow(hwnd, SW_SHOWNORMAL); UpdateWindow(hwnd);
    SetForegroundWindow(hwnd); BringWindowToTop(hwnd); SetActiveWindow(hwnd);
    begin_frame(); draw_ui(); end_frame(); g_dev->Present(nullptr, nullptr, nullptr, nullptr);
    if (!open_core(dll)) {
        MessageBoxA(nullptr, g_err[0] ? g_err : "Failed to open the trace container.",
                    "OpenMare Trace Studio", MB_ICONERROR);
        return 2;
    }
    // Re-assert the foreground over the SGL core's (hidden) window. The window is
    // already visible from above; this just brings it forward after the bring-up.
    SetForegroundWindow(hwnd); BringWindowToTop(hwnd); SetActiveWindow(hwnd);
    bool running = true;
    while (running) {
        MSG m;
        while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m); DispatchMessageA(&m);
            if (m.message == WM_QUIT) running = false;
        }
        if (!running) break;
        begin_frame(); handle_keys(); draw_ui(); end_frame();
        g_dev->Present(nullptr, nullptr, nullptr, nullptr);
        Sleep(10);   // cap ~100 fps — a scrubber needs no more, and this keeps the
                     // loop from pinning a CPU core (the "cpu revs" half of the report).
    }
    shutdown_all(); DestroyWindow(hwnd);
    return 0;
}

int main(int argc, char **argv)
{
    // GUI subsystem (-mwindows): no console pops up when launched from the desktop /
    // Start-Menu shortcut. Reattach to the parent's console when run from a terminal
    // so dev stderr ("viewer: N frames", --shot result) still surfaces.
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout); freopen("CONOUT$", "w", stderr);
    }
    const char *shot = nullptr, *gamedir = nullptr, *dll = "ddraw_Dll_orig.dll";
    int col = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--gamedir") && i + 1 < argc) gamedir = argv[++i];
        else if (!strcmp(argv[i], "--dll") && i + 1 < argc) dll = argv[++i];
        else if (!strcmp(argv[i], "--col") && i + 1 < argc) col = atoi(argv[++i]);
        else g_container = argv[i];
    }
    if (!gamedir) { fprintf(stderr, "usage: viewer.exe <container> --gamedir <winpath> [--dll D] [--shot out.bmp]\n"); return 2; }
    SetCurrentDirectoryA(gamedir); SetDllDirectoryA(gamedir);   // for the SGL core's DLL + assets
    if (shot) return do_shot(shot, dll, col);
    return do_interactive(dll);
}

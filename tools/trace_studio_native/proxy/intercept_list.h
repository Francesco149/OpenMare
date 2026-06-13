/* The SGL exports the proxy INTERCEPTS as exports (records via their body, then
 * tail-calls the real one). Single source of truth: used to (a) declare r_<name>
 * real-fn pointers, (b) resolve them by GetProcAddress, and (c) feed gen_def.py's
 * intercept set (the Makefile parses these X() entries). Everything NOT listed
 * here is a pure .def forwarder to ddraw_Dll_orig.dll.
 *
 * Only two exports are intercepted: the render program itself is captured one
 * layer down at the SGL rasterizer chokepoint (the secondary surface's
 * blit/fill/clear vtable slots), installed from sgl_InitScreen — see the
 * RASTERIZER HOOK section in ddraw_proxy.c. So the draw + state exports are now
 * plain forwarders; only windowing/DEV_PARAMS (InitScreen) and the frame
 * delimiter / arm / finalize (SwapBuffer) need an intercepting body.
 *
 * Keep this list == the function bodies in ddraw_proxy.c. */
#define SGLT_INTERCEPTS \
    X(sgl_InitScreen) \
    X(sgl_SwapBuffer)

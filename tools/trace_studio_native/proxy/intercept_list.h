/* The SGL exports the proxy INTERCEPTS (records + tail-calls the real one).
 * Single source of truth: used to (a) declare r_<name> real-fn pointers, (b)
 * resolve them by GetProcAddress, and (c) feed gen_def.py's intercept set (kept
 * in sync by the Makefile — see INTERCEPT_JSON there). Everything NOT listed
 * here is a pure .def forwarder to ddraw_Dll_orig.dll.
 *
 * Keep this list == the JSON in the Makefile == the function bodies in
 * ddraw_proxy.c. */
#define SGLT_INTERCEPTS \
    X(sgl_InitScreen) \
    X(sgl_SwapBuffer) \
    X(sgl_SetRenderSource) \
    X(sgl_SetRenderDest) \
    X(sgl_SetConstantColor) \
    X(sgl_SetBlendMode) \
    X(sgl_Set2dClippingMode) \
    X(sgl_SetColorKey) \
    X(sgl_SetTextMode) \
    X(sgl_SetActiveClipper) \
    X(sgl_ResetClipper) \
    X(sgl_AddClipRect_4i) \
    X(sgl_SetClipRect_4i) \
    X(sgl_SubClipRect_4i) \
    X(sgl_FillSolidRect) \
    X(sgl_ClearBuffer) \
    X(sgl_DrawBitmapRect) \
    X(sgl_StretchBitmapRect) \
    X(sgl_Blt_RC) \
    X(sgl_Begin3D) \
    X(sgl_Finish3D) \
    X(sgl_DrawText) \
    X(sgl_SetFont) \
    X(sgl_MemoryFont_CreateProportional) \
    X(sgl_MemoryFont_CreateKerning) \
    X(sgl_MemoryFont_CreateFixed)

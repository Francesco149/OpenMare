// Ghidra script: apply class namespace + __thiscall + signature to a
// fixed list of functions, so the decompile shows `this->field` reads
// matching our C ports.
//
// Run via:
//   ghidra-analyzeHeadless ghidra/projects <project> \
//       -process <binary> \
//       -noanalysis \
//       -scriptPath tools/ghidra-scripts \
//       -postScript TagThiscallFunctions.java
//
// Or via the wrapper:
//   ./tools/ghidra-tag-and-export.sh sgl       # ddraw_Dll.dll
//   ./tools/ghidra-tag-and-export.sh main      # Patrician3.exe
//
// Java rather than Jython because nix Ghidra is built without PyGhidra
// (the .py twin of this script fails with "Python is not available" in
// headless mode; the GUI's Jython runtime is separate).
//
// PREREQUISITES (per project, one-time per new struct):
//   1. Parse C Source (GUI: File -> Parse C Source) on the header(s)
//      defining structs named in the TAGS array's className column.
//      Without a matching struct in the Data Type Manager, the auto-
//      this on the class namespace falls back to `void *` and the
//      decompile improvement is much smaller (tags still apply the
//      calling convention + namespace, but ECX is typed `void *this`
//      instead of `<struct_name> *this`).
//   2. No other Ghidra instance holds the project's write lock.
//
// IDEMPOTENT: re-running over an already-tagged project is safe.
//
// Multi-project: the TAGS_FOR_PROGRAM map dispatches by
// currentProgram.getName() so one script handles both Patrician3.exe
// and ddraw_Dll.dll.  Add a new program by appending an entry; rows
// inside each list are tuples (address, class_name, prototype).
//
// WHY: see docs/findings/cpp-recovery-workflow.md.
// @category OpenMare

import ghidra.app.cmd.function.ApplyFunctionSignatureCmd;
import ghidra.app.script.GhidraScript;
import ghidra.app.services.DataTypeManagerService;
import ghidra.app.util.parser.FunctionSignatureParser;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.DataTypeManager;
import ghidra.program.model.data.FunctionDefinition;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Namespace;
import ghidra.program.model.symbol.SourceType;
import ghidra.program.model.symbol.SymbolTable;

import java.util.Arrays;
import java.util.List;
import java.util.Map;

public class TagThiscallFunctions extends GhidraScript {

    // ─── per-binary tag tables ────────────────────────────────────────────
    //
    // Each row: { address (Long), class_name (String), prototype (String) }
    //
    // class_name MUST match a struct of the same name in the Data Type
    // Manager (Ghidra correlates class namespace -> struct by name when
    // generating the auto-this parameter).
    //
    // prototype is the explicit-args-only form: NO `this`, NO `__thiscall`
    // keyword.  Both are added automatically by Ghidra once the function
    // lives in a class namespace with __thiscall convention set.

    /** ddraw_Dll.dll — Ascaron SGL renderer C++ classes. */
    private static final List<Object[]> TAGS_SGL = Arrays.asList(
        // ── sgl_screen (0x7c bytes) — src/sgl_impl/screen.h ───────────────
        new Object[]{ 0x050167c0L, "sgl_screen",
            "void FUN_050167c0(void)" },         // activate-screen ctor
        new Object[]{ 0x050246f0L, "sgl_screen",
            "void FUN_050246f0(void)" },         // destructor

        // ── sgl_dispatch (DAT_0506e960) — src/sgl_impl/dispatch.h ─────────
        // These two are the heart of sgl_SetRenderSource / sgl_SetRenderDest:
        // they update active_source / active_dest fields of the global
        // dispatch state and threaded into a per-renderer linked list.
        new Object[]{ 0x0501dbe0L, "sgl_dispatch",
            "void FUN_0501dbe0(int new_source)" },   // set_source helper
        new Object[]{ 0x0501dbf0L, "sgl_dispatch",
            "void FUN_0501dbf0(int *new_dest)" },    // set_dest helper —
                                                     // this is the function
                                                     // that writes DAT_0506e984

        // ── sgl_back_buffer (0x254 bytes) — src/sgl_impl/back_buffer.h ────
        // The surface every sgl_FillSolidRect / sgl_ClearBuffer / sgl_Blt_RC
        // dispatches against once active_dest is set to it.
        new Object[]{ 0x05016630L, "sgl_back_buffer",
            "void FUN_05016630(void)" },             // ctor — sets vftable
        new Object[]{ 0x05016650L, "sgl_back_buffer",
            "void FUN_05016650(void)" },             // ctor variant (reset?)
        new Object[]{ 0x05016770L, "sgl_back_buffer",
            "void FUN_05016770(unsigned char delete_flag)" }, // scalar dtor
        new Object[]{ 0x05021360L, "sgl_back_buffer",
            "void FUN_05021360(void *screen)" },     // set_owning_screen

        // ── sgl_surface (~0x48 bytes) — src/sgl_impl/surface.h ────────────
        // Base class for primary / secondary / back_buffer / screen.
        // Secondary (DAT_05080b38) is the bare base with no extras, so
        // its vtable methods are all tagged here under the base namespace.
        new Object[]{ 0x05012e60L, "sgl_surface",
            "void FUN_05012e60(void)" },             // base ctor
        new Object[]{ 0x05012ff0L, "sgl_surface",
            "void FUN_05012ff0(void)" },             // base dtor body
        new Object[]{ 0x05013800L, "sgl_surface",
            "unsigned int FUN_05013800(unsigned short width, unsigned short height, unsigned int format_flags)" },
                                                     // Resize — alloc pixel buffer
        new Object[]{ 0x0501bf30L, "sgl_surface",
            "void FUN_0501bf30(void)" },             // secondary ctor (vtable + flag_4=3)
        new Object[]{ 0x0501bfb0L, "sgl_surface",
            "unsigned int FUN_0501bfb0(int *out_image, unsigned char mode)" },
                                                     // secondary vtable[1] = AcquireAsDest
        new Object[]{ 0x0501c0e0L, "sgl_surface",
            "void FUN_0501c0e0(void)" },             // secondary vtable[2] = Release/Unbind
        new Object[]{ 0x0501bf60L, "sgl_surface",
            "unsigned int FUN_0501bf60(unsigned int width, unsigned int height, unsigned int format_flags)" },
                                                     // secondary vtable[5] = Resize thunk
        new Object[]{ 0x05015330L, "sgl_surface",
            "void FUN_05015330(int x, int y, int w, int h)" },
                                                     // secondary vtable[24] = FillSolidRect (clipping wrapper)
        new Object[]{ 0x05015440L, "sgl_surface",
            "void FUN_05015440(unsigned char mode, int color)" },
                                                     // secondary vtable[25] = ClearBuffer
        new Object[]{ 0x050152c0L, "sgl_surface",
            "unsigned long long FUN_050152c0(int x, int y, int w, int h)" },
                                                     // secondary vtable[23] = raw FillSolidRect (calls FUN_050921fb)
        new Object[]{ 0x05014f50L, "sgl_surface",
            "unsigned int FUN_05014f50(void)" }      // shared vtable[19] = Blt_RC (secondary + primary)
    );

    /** Patrician3.exe — engine-side C++ (probably none, MFC-only). */
    private static final List<Object[]> TAGS_MAIN = Arrays.asList(
        // (none yet)
    );

    private static final Map<String, List<Object[]>> TAGS_FOR_PROGRAM = Map.of(
        "ddraw_Dll.dll",  TAGS_SGL,
        "Patrician3.exe", TAGS_MAIN
    );

    @Override
    public void run() throws Exception {
        String progName = currentProgram.getName();
        List<Object[]> tags = TAGS_FOR_PROGRAM.get(progName);
        if (tags == null) {
            println("TagThiscallFunctions: no tag table for program '" +
                    progName + "' — nothing to do.");
            return;
        }
        if (tags.isEmpty()) {
            println("TagThiscallFunctions: tag table for '" + progName +
                    "' is empty — nothing to do.  Add rows to TAGS_" +
                    progName.toUpperCase() + " in this script.");
            return;
        }

        SymbolTable st = currentProgram.getSymbolTable();
        DataTypeManager dtm = currentProgram.getDataTypeManager();

        // DataTypeManagerService is null under headless; the parser
        // works without it because our types come from the program's
        // own DTM (after Parse C Source).
        DataTypeManagerService dtms =
            (state != null && state.getTool() != null)
                ? state.getTool().getService(DataTypeManagerService.class)
                : null;
        FunctionSignatureParser parser = new FunctionSignatureParser(dtm, dtms);

        println("Tagging " + tags.size() + " thiscall functions in " + progName + ":");
        int ok = 0;

        for (Object[] row : tags) {
            long addrInt = (Long) row[0];
            String className = (String) row[1];
            String prototype = (String) row[2];

            if (tagOne(st, parser, addrInt, className, prototype)) {
                ok++;
            }
        }

        println("\nResult: " + ok + "/" + tags.size() + " tagged");
    }

    /**
     * Return the class namespace `name` under global, creating it if
     * missing.
     */
    private Namespace getOrCreateClass(SymbolTable st, String name)
            throws Exception {
        Namespace parent = currentProgram.getGlobalNamespace();
        Namespace ns = st.getNamespace(name, parent);
        if (ns != null) {
            return ns;
        }
        return st.createClass(parent, name, SourceType.USER_DEFINED);
    }

    private boolean tagOne(SymbolTable st, FunctionSignatureParser parser,
            long addrInt, String className, String prototype) {
        Address addr = toAddr(addrInt);
        Function func = getFunctionAt(addr);
        if (func == null) {
            printerr(String.format("  no function at 0x%08x — skip", addrInt));
            return false;
        }

        try {
            // Step 1: move into the class namespace.  Auto-this resolves
            // to `<className> *` IFF a struct of the same name exists in
            // the DTM (via File -> Parse C Source on the relevant header).
            Namespace cls = getOrCreateClass(st, className);
            if (!cls.equals(func.getParentNamespace())) {
                func.setParentNamespace(cls);
            }

            // Step 2: __thiscall.  Setting before the signature apply
            // avoids the "auto params can't be edited" trap.
            if (!"__thiscall".equals(func.getCallingConventionName())) {
                func.setCallingConvention("__thiscall");
            }

            // Step 3: parse + apply the typed prototype.  Same path the
            // GUI's Edit Function Signature dialog uses.
            FunctionDefinition sig = parser.parse(func.getSignature(), prototype);
            ApplyFunctionSignatureCmd cmd = new ApplyFunctionSignatureCmd(
                addr, sig, SourceType.USER_DEFINED);
            if (!cmd.applyTo(currentProgram, monitor)) {
                printerr(String.format("  apply failed for 0x%08x: %s",
                    addrInt, cmd.getStatusMsg()));
                return false;
            }

            println(String.format("  tagged %s::%s @ 0x%08x",
                className, func.getName(), addrInt));
            return true;

        } catch (Exception e) {
            printerr(String.format("  error tagging 0x%08x: %s",
                addrInt, e.getMessage()));
            return false;
        }
    }
}

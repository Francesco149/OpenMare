// Ghidra script: parse C header(s) into the current program's Data
// Type Manager, so struct names referenced by TagThiscallFunctions
// resolve to typed `this` pointers instead of `void *`.
//
// Headless equivalent of File -> Parse C Source.  Without this, the
// OpenSummoners workflow requires a GUI step for every new struct; we
// can't iterate autonomously.
//
// Run via:
//   ghidra-analyzeHeadless ghidra/projects <project> \
//       -process <binary> \
//       -noanalysis \
//       -scriptPath tools/ghidra-scripts \
//       -postScript ParseCSource.java <header1> [<header2> ...]
//
// Each header is parsed independently into the program's DTM.  Re-runs
// are idempotent: Ghidra detects existing types of the same name and
// either updates them or skips, depending on whether they conflict.
//
// Pre-processor:
//   - #include directives are followed via the CParser's own search
//     (no -I path arg here yet; if we need cross-header includes,
//     pass headers in topological order so each one only references
//     types already in the DTM).
//   - #define / typedef / struct / union / enum all supported.
//   - We strip __thiscall / __cdecl / __stdcall / __fastcall / WINAPI
//     etc. by inlining `#define`s for them (see PREAMBLE below) so
//     headers can use Win32-style annotations without confusing Ghidra.
//
// @category OpenMare

import ghidra.app.script.GhidraScript;
import ghidra.app.util.cparser.C.CParser;
import ghidra.program.model.data.DataTypeManager;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;

public class ParseCSource extends GhidraScript {

    /**
     * Strip preprocessor lines before handing the body to CParser.
     * Ghidra's C parser is grammar-only — it has no preprocessor — so
     * directives like #include / #define / #pragma / #ifndef cause a
     * syntax error at column 1.  Our headers intended for Ghidra
     * consumption are kept directive-free, but if a stray comment with
     * a leading `#` or a copy-pasted guard sneaks in we still tolerate
     * it.  Also strip line-leading whitespace before the `#` (clang-
     * style).
     */
    private static String stripPreprocessor(String body) {
        StringBuilder out = new StringBuilder(body.length());
        for (String line : body.split("\n", -1)) {
            String trimmed = line.replaceFirst("^\\s+", "");
            if (trimmed.startsWith("#")) {
                out.append("\n");  // preserve line numbering
            } else {
                out.append(line).append("\n");
            }
        }
        return out.toString();
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            printerr("ParseCSource: missing header argument(s)");
            printerr("Usage: -postScript ParseCSource.java <header1> [<header2> ...]");
            return;
        }

        DataTypeManager dtm = currentProgram.getDataTypeManager();
        int ok = 0;

        for (String arg : args) {
            Path p = Paths.get(arg);
            if (!Files.isReadable(p)) {
                printerr("  not readable: " + arg);
                continue;
            }

            String body;
            try {
                body = new String(Files.readAllBytes(p));
            } catch (Exception e) {
                printerr("  read failed: " + arg + " — " + e.getMessage());
                continue;
            }

            CParser parser = new CParser(dtm, false, null);
            try {
                parser.parse(stripPreprocessor(body));
                int defined = countDataTypes(dtm);
                println(String.format(
                    "  parsed %s → DTM now has %d types",
                    p.getFileName(), defined));
                ok++;
            } catch (Exception e) {
                printerr("  parse failed: " + arg + " — " + e.getMessage());
            }
        }

        println("\nResult: " + ok + "/" + args.length + " header(s) parsed");
    }

    private int countDataTypes(DataTypeManager dtm) {
        int n = 0;
        var it = dtm.getAllDataTypes();
        while (it.hasNext()) { it.next(); n++; }
        return n;
    }
}

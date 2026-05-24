// Quick diagnostic: enumerate the class namespaces Ghidra has identified
// in the current program.  Used to check whether the auto-analyzer's
// RTTI step picked up the MSVC C++ vtables in ddraw_Dll.dll.
//
// Run via:
//   ghidra-analyzeHeadless ghidra/projects openmare-sgl \
//       -process ddraw_Dll.dll -noanalysis \
//       -scriptPath tools/ghidra-scripts \
//       -postScript DumpClasses.java
//
// @category OpenMare

import ghidra.app.script.GhidraScript;
import ghidra.program.model.symbol.Namespace;
import ghidra.program.model.symbol.SymbolTable;
import ghidra.program.model.symbol.SymbolType;
import ghidra.program.model.symbol.SymbolIterator;
import ghidra.program.model.symbol.Symbol;

import java.util.ArrayList;
import java.util.List;

public class DumpClasses extends GhidraScript {
    @Override
    public void run() throws Exception {
        SymbolTable st = currentProgram.getSymbolTable();
        Namespace global = currentProgram.getGlobalNamespace();

        List<String> classNames = new ArrayList<>();
        SymbolIterator it = st.getDefinedSymbols();
        int total = 0;
        while (it.hasNext()) {
            Symbol s = it.next();
            if (s.getSymbolType() == SymbolType.CLASS) {
                Namespace ns = (Namespace) s.getObject();
                classNames.add(ns.getName(true));
                total++;
            }
        }
        java.util.Collections.sort(classNames);

        println("=== Class namespaces in " + currentProgram.getName() + " ===");
        println("Total: " + total);
        for (String n : classNames) println("  " + n);

        // Also count functions per calling convention
        int thiscall = 0, stdcall = 0, cdecl = 0, fastcall = 0, other = 0;
        var fmgr = currentProgram.getFunctionManager();
        for (var f : fmgr.getFunctions(true)) {
            String cc = f.getCallingConventionName();
            if ("__thiscall".equals(cc)) thiscall++;
            else if ("__stdcall".equals(cc)) stdcall++;
            else if ("__cdecl".equals(cc)) cdecl++;
            else if ("__fastcall".equals(cc)) fastcall++;
            else other++;
        }
        println("\n=== Function calling conventions ===");
        println("  __thiscall: " + thiscall);
        println("  __stdcall:  " + stdcall);
        println("  __cdecl:    " + cdecl);
        println("  __fastcall: " + fastcall);
        println("  other:      " + other);
    }
}

// Diagnostic: print the typed signature of a function at a given address,
// including the actual DataType object behind each parameter.  Useful for
// verifying ParseCSource + TagThiscallFunctions left a fully-resolved
// `this` type (vs a stub size-1 placeholder) on a tagged function.
//
// @category OpenMare

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.Pointer;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Parameter;

public class DumpFnSig extends GhidraScript {

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            printerr("Usage: DumpFnSig.java <hexAddress>");
            return;
        }

        Address addr = toAddr(Long.parseLong(args[0], 16));
        Function f = getFunctionAt(addr);
        if (f == null) {
            printerr("no function at " + addr);
            return;
        }
        println("Function: " + f.getName(true));
        println("  parent ns: " + f.getParentNamespace().getName(true));
        println("  conv:      " + f.getCallingConventionName());
        println("  signature: " + f.getSignature());

        for (Parameter p : f.getParameters()) {
            DataType pdt = p.getDataType();
            String dtInfo = pdt.getPathName() + " (size=" + pdt.getLength() + ")";
            if (pdt instanceof Pointer) {
                DataType pointee = ((Pointer) pdt).getDataType();
                dtInfo += " → " + pointee.getPathName() +
                         " (size=" + pointee.getLength() + ")";
            }
            println("    " + p.getName() + ": " + dtInfo);
        }
    }
}

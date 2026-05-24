// Diagnostic: list all non-builtin Data Types in the current program's
// DTM.  Useful for verifying ParseCSource picked up the types we
// expected.
//
// @category OpenMare

import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.DataTypeManager;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

public class DumpDataTypes extends GhidraScript {

    @Override
    public void run() throws Exception {
        DataTypeManager dtm = currentProgram.getDataTypeManager();
        String filter = (getScriptArgs().length > 0) ? getScriptArgs()[0] : null;

        List<String> names = new ArrayList<>();
        var it = dtm.getAllDataTypes();
        while (it.hasNext()) {
            DataType d = it.next();
            String name = d.getPathName();
            if (filter == null || name.toLowerCase().contains(filter.toLowerCase())) {
                names.add(String.format("  %s  [size=%d]", name, d.getLength()));
            }
        }
        Collections.sort(names);
        println("=== DTM types" + (filter != null ? " matching '" + filter + "'" : "") + " ===");
        for (String n : names) println(n);
        println("Total: " + names.size());
    }
}

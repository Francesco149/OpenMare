// Ghidra script: walk a vtable at a given VA and create functions at
// each slot's target address, so subsequent decompile passes pick
// them up.
//
// Background: when CParserUtils.parseHeaderFiles + RTTI auto-analysis
// don't trigger function discovery on every vtable target, we end up
// with method implementations that exist as code but have no Function
// object — so they're missing from docs/decompiled-sgl/by-address/.
// This script fills those gaps.
//
// Run via:
//   ghidra-analyzeHeadless ghidra/projects <project> \
//       -process <binary> \
//       -noanalysis \
//       -scriptPath tools/ghidra-scripts \
//       -postScript CreateVtableFunctions.java <vtable_va> <slot_count>
//
// Example (sgl_back_buffer vtable, 50 slots):
//   -postScript CreateVtableFunctions.java 0x5050d70 50
//
// @category OpenMare

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public class CreateVtableFunctions extends GhidraScript {

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            printerr("Usage: CreateVtableFunctions.java <vtable_va_hex> <slot_count>");
            return;
        }

        long vtableVa = Long.parseLong(args[0].replaceFirst("^0x", ""), 16);
        int slotCount = Integer.parseInt(args[1]);

        Address vtable = toAddr(vtableVa);
        println(String.format(
            "Walking vtable @ 0x%x for %d slots", vtableVa, slotCount));

        int created = 0;
        int existing = 0;
        int skipped = 0;
        for (int i = 0; i < slotCount; i++) {
            Address slotAddr = vtable.add(i * 4L);
            Address target;
            try {
                target = toAddr(getInt(slotAddr) & 0xFFFFFFFFL);
            } catch (Exception e) {
                printerr(String.format("  slot %d @ 0x%x: read failed: %s",
                    i, slotAddr.getOffset(), e.getMessage()));
                skipped++;
                continue;
            }

            if (target.getOffset() == 0) {
                skipped++;
                continue;
            }
            Function existingFn = getFunctionAt(target);
            if (existingFn != null) {
                existing++;
                continue;
            }
            Function newFn = createFunction(target, null);
            if (newFn != null) {
                created++;
                println(String.format(
                    "  slot %2d (offset 0x%02x) → 0x%08x: created %s",
                    i, i * 4, target.getOffset(), newFn.getName()));
            } else {
                printerr(String.format(
                    "  slot %2d (offset 0x%02x) → 0x%08x: createFunction failed",
                    i, i * 4, target.getOffset()));
                skipped++;
            }
        }

        println(String.format(
            "Done: %d created, %d existing, %d skipped (of %d slots)",
            created, existing, skipped, slotCount));
    }
}

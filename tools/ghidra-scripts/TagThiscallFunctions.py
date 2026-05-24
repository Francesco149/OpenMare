# Apply class namespace + __thiscall + signature to a fixed list of
# functions, so the decompile shows `this->field` reads matching our
# C ports.
#
# Run this in the GUI via Script Manager (Window -> Script Manager,
# refresh, find TagThiscallFunctions, double-click).  For headless
# use, run the .java twin instead — nix Ghidra is built without
# PyGhidra and Jython is not available outside the GUI.
#
# PREREQUISITES (per project, one-time per new struct):
#   1. Parse C Source on the relevant header (e.g. when SGL classes
#      get ported into src/sgl_impl/*.h, run File -> Parse C Source
#      on them so the struct names show up in the Data Type Manager).
#      Without a matching struct, the auto-this on the class namespace
#      falls back to `void *`.
#   2. No other instance has the project open with a write lock.
#
# IDEMPOTENT: re-running over an already-tagged project is safe; each
# step is a no-op when the target state already matches.
#
# Multi-project: TAGS_FOR_PROGRAM dispatches by currentProgram.getName()
# so one script handles both Patrician3.exe and ddraw_Dll.dll.
#
# WHY: see docs/findings/cpp-recovery-workflow.md.

# @category OpenMare
# @menupath Tools.OpenMare.Tag Thiscall Functions

from ghidra.app.util.parser import FunctionSignatureParser
from ghidra.app.services import DataTypeManagerService
from ghidra.app.cmd.function import ApplyFunctionSignatureCmd
from ghidra.program.model.symbol import SourceType


# ─── per-binary tag tables ─────────────────────────────────────────────────
#
# Each row: (address, class_name, prototype)
#
# class_name MUST match a struct of the same name in the Data Type
# Manager.  Prototype is the explicit-args-only form: no `this`, no
# `__thiscall` keyword — both are added by Ghidra.

# ddraw_Dll.dll — Ascaron SGL renderer C++ classes.
TAGS_SGL = [
    # (none yet — populate as we identify Screen / Clipper / Backbuffer
    #  constructors and methods through Ghidra GUI exploration)
]

# Patrician3.exe — engine-side C++ (probably none, MFC-only).
TAGS_MAIN = [
    # (none yet)
]

TAGS_FOR_PROGRAM = {
    "ddraw_Dll.dll":  TAGS_SGL,
    "Patrician3.exe": TAGS_MAIN,
}


# ─── helpers ───────────────────────────────────────────────────────────────

def get_or_create_class(st, name):
    parent = currentProgram.getGlobalNamespace()
    ns = st.getNamespace(name, parent)
    if ns is not None:
        return ns
    return st.createClass(parent, name, SourceType.USER_DEFINED)


def tag_one(st, parser, addr_int, class_name, prototype):
    addr = toAddr(addr_int)
    func = getFunctionAt(addr)
    if func is None:
        printerr("  no function at 0x%08x — skip" % addr_int)
        return False

    try:
        cls = get_or_create_class(st, class_name)
        if cls != func.getParentNamespace():
            func.setParentNamespace(cls)

        if func.getCallingConventionName() != "__thiscall":
            func.setCallingConvention("__thiscall")

        sig = parser.parse(func.getSignature(), prototype)
        cmd = ApplyFunctionSignatureCmd(addr, sig, SourceType.USER_DEFINED)
        if not cmd.applyTo(currentProgram, monitor):
            printerr("  apply failed for 0x%08x: %s" % (addr_int, cmd.getStatusMsg()))
            return False

        println("  tagged %s::%s @ 0x%08x" % (class_name, func.getName(), addr_int))
        return True

    except Exception as e:
        printerr("  error tagging 0x%08x: %s" % (addr_int, str(e)))
        return False


def run():
    prog_name = currentProgram.getName()
    tags = TAGS_FOR_PROGRAM.get(prog_name)
    if tags is None:
        println("TagThiscallFunctions: no tag table for program '%s' — nothing to do." % prog_name)
        return
    if not tags:
        println("TagThiscallFunctions: tag table for '%s' is empty." % prog_name)
        return

    st = currentProgram.getSymbolTable()
    dtm = currentProgram.getDataTypeManager()
    dtms = None
    if state is not None and state.getTool() is not None:
        dtms = state.getTool().getService(DataTypeManagerService)
    parser = FunctionSignatureParser(dtm, dtms)

    println("Tagging %d thiscall functions in %s:" % (len(tags), prog_name))
    ok = 0
    for addr_int, class_name, prototype in tags:
        if tag_one(st, parser, addr_int, class_name, prototype):
            ok += 1

    println("\nResult: %d/%d tagged" % (ok, len(tags)))


run()

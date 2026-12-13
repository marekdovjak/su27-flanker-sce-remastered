// Decompilation project, phase 1: calling conventions Ghidra guessed in a way that reads badly.
// Arguments: <outfile> [apply]
//   A __fastcall function whose only parameter is ECX is, in this MSVC 4.2 C++ program, a
//   method: __thiscall with no stack parameters. Both pass ECX and clean the stack the same
//   way, so the change does not alter what the code does; the decompiler then shows `this`.
//   Functions with more register parameters (EDX too) are left alone: they look like
//   hand-written assembler (results in EDX:EAX) and need a look of their own.
//   Without "apply" it only lists. With "apply" (and tools\re.ps1 -Write) it changes them.
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayList;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Function.FunctionUpdateType;
import ghidra.program.model.listing.Parameter;
import ghidra.program.model.symbol.SourceType;

public class FixConventions extends GhidraScript {
  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    boolean apply = a.length > 1 && a[1].equals("apply");
    int changed = 0, candidates = 0;
    try (PrintWriter w = new PrintWriter(new File(a[0]), "UTF-8")) {
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal()) continue;
        if (!"__fastcall".equals(f.getCallingConventionName())) continue;
        if (f.getParameterCount() != 1) continue;
        Parameter p = f.getParameter(0);
        if (!p.isRegisterVariable() || !p.getRegister().getName().equals("ECX")) continue;
        candidates++;
        w.printf("%s %s%n", f.getEntryPoint(), f.getPrototypeString(false, false));
        if (!apply) continue;
        f.updateFunction("__thiscall", f.getReturn(), new ArrayList<Parameter>(),
            FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.ANALYSIS);
        changed++;
      }
      w.printf("candidates %d, changed %d%n", candidates, changed);
    }
    println(String.format("FixConventions: candidates %d, changed %d", candidates, changed));
  }
}

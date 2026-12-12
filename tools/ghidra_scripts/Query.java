// Phase 7: small queries for the reverse engineering notes.
// Arguments: <outfile> then any number of
//   refs:<lo>-<hi>   every reference to addresses lo..hi (hex): from, type, instruction, function
//   dec:<addr>       decompiled C of the function containing addr
//   callers:<addr>   callers of the function containing addr
//   mk:<addr>        decompiled C of code Ghidra did not recognize as a function: creates one at addr first
//   dis:<lo>-<hi>    disassembly
//   grep:<regex>     every instruction whose text matches (Java regex, found anywhere in it), e.g.
//                    "grep:\\+ 0x69\\]" (in PowerShell quote it; a comma cannot be used)
// @category Flanker

import java.io.File;
import java.io.PrintWriter;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.symbol.Reference;

public class Query extends GhidraScript {
  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DecompInterface dec = new DecompInterface();
    dec.openProgram(currentProgram);
    try (PrintWriter w = new PrintWriter(new File(a[0]), "UTF-8")) {
      for (int i = 1; i < a.length; i++) {
        String q = a[i];
        w.println("==== " + q);
        if (q.startsWith("refs:")) {
          String[] r = q.substring(5).split("-");
          Address lo = toAddr(r[0]), hi = toAddr(r[1]);
          for (Address p = lo; p.compareTo(hi) <= 0; p = p.add(1)) {
            for (Reference ref : getReferencesTo(p)) {
              Instruction ins = getInstructionAt(ref.getFromAddress());
              Function f = getFunctionContaining(ref.getFromAddress());
              w.printf("%s <- %s %-6s %-40s %s%n", p, ref.getFromAddress(), ref.getReferenceType().getName(),
                  ins != null ? ins.toString() : "[data]", f != null ? f.getEntryPoint() + " " + f.getName() : "");
            }
          }
        } else if (q.startsWith("dec:")) {
          Function f = getFunctionContaining(toAddr(q.substring(4)));
          if (f == null) { w.println("no function"); continue; }
          DecompileResults res = dec.decompileFunction(f, 120, monitor);
          w.println(res.decompileCompleted() ? res.getDecompiledFunction().getC() : "decompile failed");
        } else if (q.startsWith("mk:")) {
          Address p = toAddr(q.substring(3));
          disassemble(p);
          Function f = getFunctionAt(p);
          if (f == null) f = createFunction(p, null);
          if (f == null) { w.println("no function"); continue; }
          DecompileResults res = dec.decompileFunction(f, 120, monitor);
          w.println(res.decompileCompleted() ? res.getDecompiledFunction().getC() : "decompile failed");
        } else if (q.startsWith("dis:")) {
          String[] r = q.substring(4).split("-");
          Address hi = toAddr(r[1]);
          for (Address p = toAddr(r[0]); p.compareTo(hi) < 0; ) {
            Instruction ins = getInstructionAt(p);
            if (ins == null && disassemble(p)) ins = getInstructionAt(p);
            if (ins == null) { w.println(p + "  ??"); p = p.add(1); continue; }
            w.println(p + "  " + ins);
            p = p.add(ins.getLength());
          }
        } else if (q.startsWith("grep:")) {
          java.util.regex.Pattern pat = java.util.regex.Pattern.compile(q.substring(5));
          for (Instruction ins : currentProgram.getListing().getInstructions(true)) {
            if (!pat.matcher(ins.toString()).find()) continue;
            Function f = getFunctionContaining(ins.getAddress());
            w.printf("%s  %-40s %s%n", ins.getAddress(), ins, f != null ? f.getEntryPoint() + " " + f.getName() : "");
          }
        } else if (q.startsWith("callers:")) {
          Function f = getFunctionContaining(toAddr(q.substring(8)));
          if (f == null) { w.println("no function"); continue; }
          for (Function c : f.getCallingFunctions(monitor)) w.println(c.getEntryPoint() + " " + c.getName());
        }
      }
    }
    dec.dispose();
  }
}

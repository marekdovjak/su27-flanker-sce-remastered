// Decompilation project, phase 5: every function's prototype against its code (read-only).
// Arguments: <outfile>
//   "# ret": the RET n in its body against the bytes its convention pops (__stdcall/__thiscall: its stack
//     parameters, others 0): ShowStartupPicture was __stdcall with RET, RotatePoints __thiscall with RET.
//   "# cleanup-after-calleepops": a callee-pops function whose callers pop after it too (ADD ESP,n).
//   "# cdecl-args": a caller-pops function whose callers pop more than its parameters (PolygonFromVertices had 6
//     of its 7, Handle_make 1 of 2); varargs functions (DebugPrintf) show here too.
//   "# cdecl-fewer": one whose parameters are more than the fewest PUSHes before a call to it (0x42BA30 had 24
//     "parameters" that were its own locals beyond a __chkstk frame).
// IndirectCalls.java checks the stack depth through the functions with calls through pointers; this one the
// prototypes themselves. Run after ApplyNames.java; fix what it lists in tools\ghidra_names.txt.
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

public class ProtoCheck extends GhidraScript {
  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    Register esp = currentProgram.getRegister("ESP");
    int bad1 = 0, bad2 = 0;
    try (PrintWriter w = new PrintWriter(new File(a[0]), "UTF-8")) {
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal()) continue;
        String cc = f.getCallingConventionName();
        int params = 0;
        for (Parameter p : f.getParameters()) if (p.isStackVariable()) params += (p.getLength() + 3) & ~3;
        boolean calleePops = "__stdcall".equals(cc) || "__thiscall".equals(cc);
        int want = calleePops ? params : 0;
        Set<Long> rets = new TreeSet<>();
        for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
          if (!ins.getMnemonicString().equals("RET")) continue;
          rets.add(ins.getNumOperands() > 0 && ins.getScalar(0) != null ? ins.getScalar(0).getValue() : 0L);
        }
        String sig = f.getPrototypeString(true, false);
        if (rets.size() == 1 && rets.iterator().next() != want) {
          w.println("# ret " + f.getEntryPoint() + " " + cc + " params " + params + " RET " + rets + "   " + sig);
          bad1++;
        } else if (rets.size() > 1) {
          w.println("# rets " + f.getEntryPoint() + " " + cc + " params " + params + " RET " + rets + "   " + sig);
        }
        // the callers' cleanup
        Map<Integer, Integer> cleanups = new TreeMap<>();
        int calls = 0;
        for (Reference r : getReferencesTo(f.getEntryPoint())) {
          if (!r.getReferenceType().isCall()) continue;
          Instruction ins = getInstructionAt(r.getFromAddress());
          if (ins == null) continue;
          calls++;
          Instruction nx = ins.getNext();
          int c = 0;
          if (nx != null && nx.getMnemonicString().equals("ADD") && esp.equals(nx.getRegister(0)) && nx.getScalar(1) != null) c = (int) nx.getScalar(1).getValue();
          else if (nx != null && nx.getMnemonicString().equals("POP") && nx.getRegister(0) != null && nx.getRegister(0).getName().equals("ECX")) c = 4;
          cleanups.merge(c, 1, Integer::sum);
        }
        if (calls == 0) continue;
        int min = Collections.min(cleanups.keySet()), max = Collections.max(cleanups.keySet());
        if (calleePops && max > 0 && cleanups.getOrDefault(0, 0) == 0) {
          w.println("# cleanup-after-calleepops " + f.getEntryPoint() + " " + cc + " params " + params + " cleanups " + cleanups + "   " + sig);
          bad2++;
        } else if (!calleePops && rets.size() == 1 && rets.contains(0L) && params > 0 && max < params) {
          // count the PUSHes before each call (to the previous call or a label) for a second opinion
          int fewest = Integer.MAX_VALUE;
          for (Reference r : getReferencesTo(f.getEntryPoint())) {
            if (!r.getReferenceType().isCall()) continue;
            Instruction ins = getInstructionAt(r.getFromAddress());
            if (ins == null) continue;
            int pushes = 0;
            for (Instruction p = ins.getPrevious(); p != null && !p.getFlowType().isCall() && !p.getFlowType().isJump()
                && !p.getFlowType().isTerminal(); p = p.getPrevious()) {
              if (p.getMnemonicString().equals("PUSH")) pushes += 4;
              if (currentProgram.getReferenceManager().getReferenceCountTo(p.getAddress()) > 0) break;
            }
            fewest = Math.min(fewest, pushes);
          }
          if (fewest < params) {
            w.println("# cdecl-fewer " + f.getEntryPoint() + " " + cc + " params " + params + " pushes(min) " + fewest + " cleanups " + cleanups + "   " + sig);
            bad2++;
          }
        } else if (!calleePops && rets.size() == 1 && rets.contains(0L) && (min > params || (cleanups.size() == 1 && min != params && min > 0))) {
          w.println("# cdecl-args " + f.getEntryPoint() + " " + cc + " params " + params + " cleanups " + cleanups + "   " + sig);
          bad2++;
        }
      }
      w.println("# ProtoCheck: RET against the convention " + bad1 + ", callers' cleanup " + bad2);
    }
  }
}

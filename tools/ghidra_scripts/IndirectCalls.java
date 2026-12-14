// Decompilation project, phase 5: the calling convention of every call through a pointer (CALL EAX, CALL [EAX+0x10]).
// Arguments: <outfile> [apply]
//   Ghidra does not know what a pointer calls, so it decompiles such a call with its default model (__stdcall)
//   and the parameters it finds on the stack: a method's `this` (ECX) is not shown, and where the stack depth
//   is unclear the arguments are wrong (FUN_004159c0: its stream's slots were called through stack slots).
//   Compiled, a call through `code *` is a __cdecl call without ECX. This script decides each call's
//   convention from the code around it and, with "apply", writes a call-site override (Ghidra's "Override
//   Signature"), which the decompiler then uses; the export prints the call through a matching type.
//   The rules (MSVC 4.2 code):
//     - ADD ESP,n right after the call: the caller cleans the stack, __cdecl with n/4 parameters. Nothing is
//       written: `code` is already a __cdecl function.
//     - otherwise the callee cleans the stack (or there are no parameters): __thiscall if ECX is written
//       after the previous call and before this one (MOV/LEA/POP ECX ...), is not the base of the call's own
//       operand (CALL [ECX+8]: ECX holds the vtable, not `this`) and is not pushed after it was written (then
//       it was an argument); paths are followed back through jumps, and an ECX the function got at its entry
//       and did not change is its own `this` (a method calling a table of methods). Else __stdcall. Its number
//       of stack parameters is the decompiler's (its stack analysis).
//   Then the stack depth is followed through the whole function with these purges (direct calls: the callee's
//   RET n; __chkstk; frames with EBP): every RET must be at depth 0 and paths must meet at the same depth. Where
//   it does not add up, the PUSHes counted back to the previous call (from the entry without the prologue's
//   register saves) replace the decompiler's count, all at once or one call at a time, if that makes it add up
//   (FUN_004159c0: the decompiler took 1 parameter for a stream's write(buf, 2)). Functions that still do not
//   add up are listed ("# stack"), and so are __stdcall/__thiscall functions whose prototype's stack
//   parameters differ from their RET n ("# prototype"): compiled from C, they and their callers would disagree.
//   The override's type is generic: int __thiscall (void *this, int, ...) or int __stdcall (int, ...), one int
//   per 4 bytes of stack. A call site that already has an override is left as it is (listed as "kept").
//   Without "apply" it only lists. With "apply" (and tools\re.ps1 -Write) it writes the overrides.
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.HashMap;
import java.util.Iterator;
import java.util.Map;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.FunctionDefinitionDataType;
import ghidra.program.model.data.IntegerDataType;
import ghidra.program.model.data.ParameterDefinition;
import ghidra.program.model.data.ParameterDefinitionImpl;
import ghidra.program.model.data.PointerDataType;
import ghidra.program.model.data.VoidDataType;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.pcode.HighFunction;
import ghidra.program.model.pcode.HighFunctionDBUtil;
import ghidra.program.model.pcode.PcodeOp;
import ghidra.program.model.pcode.PcodeOpAST;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.Namespace;
import ghidra.program.model.symbol.Symbol;

public class IndirectCalls extends GhidraScript {
  private Register ecx, esp;

  /** a call-site override that is __cdecl itself (given by the names file for its parameters or result) */
  private static boolean isCdecl(ghidra.program.model.symbol.Symbol sym) {
    ghidra.program.model.pcode.DataTypeSymbol d = HighFunctionDBUtil.readOverride(sym);
    if (d == null || !(d.getDataType() instanceof ghidra.program.model.data.FunctionDefinition)) return false;
    return "__cdecl".equals(((ghidra.program.model.data.FunctionDefinition) d.getDataType()).getCallingConventionName());
  }

  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    boolean apply = a.length > 1 && a[1].equals("apply");
    ecx = currentProgram.getRegister("ECX");
    esp = currentProgram.getRegister("ESP");
    DecompInterface dec = new DecompInterface();
    DecompileOptions opt = new DecompileOptions();
    opt.grabFromProgram(currentProgram);
    dec.setOptions(opt);
    dec.openProgram(currentProgram);
    int[] count = new int[6];  // cdecl, thiscall, stdcall, none (stdcall 0), kept, differ
    int written = 0, stackBad = 0, stackFixed = 0, removed = 0;
    try (PrintWriter w = new PrintWriter(new File(a[0]), "UTF-8")) {
      w.println("# call      function                       kind      params  cleanup  pushes  ecx      note");
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        monitor.checkCancelled();
        if (f.isThunk() || f.isExternal()) continue;
        // the call sites through a pointer
        Map<Address, Instruction> calls = new java.util.TreeMap<>();
        for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
          if (ins.getFlowType().isCall() && ins.getFlowType().isComputed()) calls.put(ins.getAddress(), ins);
        }
        if (calls.isEmpty()) continue;
        Map<Address, Symbol> overrides = new HashMap<>();
        Namespace ovns = currentProgram.getSymbolTable().getNamespace("override", f);
        if (ovns != null) {
          for (Symbol s : currentProgram.getSymbolTable().getSymbols(ovns)) overrides.put(s.getAddress(), s);
        }
        // the decompiler's parameters of each (without an override: what its stack analysis found)
        Map<Address, Integer> decBytes = new HashMap<>();
        DecompileResults r = dec.decompileFunction(f, 120, monitor);
        HighFunction hf = r == null ? null : r.getHighFunction();
        if (hf != null) {
          Iterator<PcodeOpAST> ops = hf.getPcodeOps();
          while (ops.hasNext()) {
            PcodeOpAST op = ops.next();
            if (op.getOpcode() != PcodeOp.CALLIND) continue;
            int bytes = 0;
            for (int i = 1; i < op.getNumInputs(); i++) bytes += (op.getInput(i).getSize() + 3) & ~3;
            decBytes.put(op.getSeqnum().getTarget(), bytes);
          }
        }
        Map<Address, Integer> purge = new HashMap<>();
        Map<Address, Integer> alt = new java.util.TreeMap<>();  // the PUSHes counted, where they differ
        Map<Address, String> kinds = new HashMap<>();
        java.util.List<String> lines = new java.util.ArrayList<>();
        for (Instruction ins : calls.values()) {
          Address at = ins.getAddress();
          // the caller's cleanup
          // (MSVC's scheduler may put an instruction or two that do not touch ESP between the call and its ADD
          // ESP,n: TextItem_draw's MOV AL,[ESP+0x13]; such calls were taken for methods until 2026-12-13)
          int cleanup = cleanupAfter(ins);
          // what ECX holds at the call: written after the last call ("set"), still the caller's own ECX
          // ("entry"), or not this
          Integer db = decBytes.get(at);
          if (db == null) continue;  // the decompiler resolved it (an import's slot): not a call through a pointer
          if (importCalled(f, ins) != null) {
            // an import kept in a register (MOV EDI,[IAT]; CALL EDI): its own prototype is right, no override
            // (MainWindowProc's MoveWindow had one with 4 parameters for its 6 until 2026-12-13)
            if (overrides.containsKey(at)) {
              lines.add(String.format("%s  %-30s import    override removed", at, f.getName()));
              if (apply) overrides.get(at).delete();
              removed++;
            }
            continue;
          }
          String ecxState = ecxBefore(f, ins, 0, new java.util.HashSet<>());
          if (ecxState.equals("entry")) {
            ecxState = "__thiscall".equals(f.getCallingConventionName()) ? "entry" : "entry-not-this";
          }
          for (Object o : ins.getInputObjects()) {
            if (o instanceof Register && ((Register) o).getBaseRegister().equals(ecx.getBaseRegister())) ecxState = "operand";
          }
          // PUSHes back to the previous call or the start of the block; from the entry without the prologue's
          // saves of EBX, ESI, EDI, EBP (as many as the epilogue pops): a second guess at the parameters
          int pushes = 0;
          java.util.List<Instruction> regPushes = new java.util.ArrayList<>();
          boolean atEntry = false;
          for (Instruction cur = ins.getPrevious(); cur != null && f.getBody().contains(cur.getAddress())
              && cur.getFallThrough() != null && !cur.getFlowType().isCall(); cur = cur.getPrevious()) {
            if (cur.getMnemonicString().equals("PUSH")) {
              pushes += 4;
              Register pr = cur.getRegister(0);
              if (pr != null && java.util.Set.of("EBX", "ESI", "EDI", "EBP").contains(pr.getName())) regPushes.add(0, cur);
            }
            if (cur.getAddress().equals(f.getEntryPoint())) atEntry = true;
            if (currentProgram.getReferenceManager().getReferenceCountTo(cur.getAddress()) > 0) break;
          }
          if (atEntry) pushes -= 4 * Math.min(regPushes.size(), epilogueSaves(f));
          String kind, note = "";
          int params;
          if (cleanup >= 0) {
            kind = "cdecl";
            params = cleanup / 4;
            count[0]++;
          } else {
            params = db / 4;
            if (ecxState.equals("set") || ecxState.equals("entry")) {
              kind = "thiscall";
              count[1]++;
            } else if (params == 0) {
              kind = "none";
              count[3]++;
            } else {
              kind = "stdcall";
              count[2]++;
            }
            if (ecxState.equals("mixed") || ecxState.equals("?")) {
              note += " unsure";
              count[5]++;
            }
          }
          if (overrides.containsKey(at) && cleanup >= 0 && !isCdecl(overrides.get(at))) {
            // the caller pops: __cdecl, which needs no override (an earlier run took it for a callee-pops call);
            // a __cdecl override stays (the names file's c line, e.g. for a result the code reads: 0x424D80)
            note += " override removed";
            if (apply) overrides.get(at).delete();
            removed++;
            overrides.remove(at);
          }
          if (overrides.containsKey(at)) {
            ghidra.program.model.pcode.DataTypeSymbol d = HighFunctionDBUtil.readOverride(overrides.get(at));
            if (d != null) {
              var sig = (ghidra.program.model.listing.FunctionSignature) d.getDataType();
              String cc = sig.getCallingConventionName();
              int n = 0;
              for (var pd : sig.getArguments()) n += (pd.getLength() + 3) / 4;
              kind = "__thiscall".equals(cc) ? "thiscall" : "__stdcall".equals(cc) ? "stdcall" : "cdecl";
              params = kind.equals("thiscall") ? n - 1 : n;
            }
            note += " kept";
            count[4]++;
          } else if (apply && (kind.equals("thiscall") || kind.equals("stdcall"))) {
            HighFunctionDBUtil.writeOverride(f, at, signature(kind.equals("thiscall"), params));
            written++;
          }
          purge.put(at, kind.equals("thiscall") || kind.equals("stdcall") ? params * 4 : 0);
          if ((kind.equals("thiscall") || kind.equals("stdcall")) && pushes >= 0 && pushes != params * 4) {
            alt.put(at, pushes);
          }
          kinds.put(at, kind);
          lines.add(String.format("%s  %-30s %-9s %6d  %7d  %6d  %-8s %s", at, f.getName(), kind, params, cleanup,
              pushes, ecxState, note.trim()));
        }
        // the stack depth through the function with these conventions: every RET at depth 0, paths agreeing
        String bad = stackCheck(f, purge);
        if (bad != null && !alt.isEmpty()) {
          // the decompiler's count is wrong somewhere: try the PUSHes counted, all of them, then one at a time
          Map<Address, Integer> fixed = null;
          Map<Address, Integer> all = new HashMap<>(purge);
          all.putAll(alt);
          if (stackCheck(f, all) == null) {
            fixed = alt;
          } else {
            for (Map.Entry<Address, Integer> e : alt.entrySet()) {
              Map<Address, Integer> one = new HashMap<>(purge);
              one.put(e.getKey(), e.getValue());
              if (stackCheck(f, one) == null) {
                fixed = Map.of(e.getKey(), e.getValue());
                break;
              }
            }
          }
          if (fixed != null) {
            bad = null;
            for (Map.Entry<Address, Integer> e : fixed.entrySet()) {
              w.println("# stack " + f.getName() + ": " + e.getKey() + " has " + e.getValue() / 4
                  + " stack parameters (the PUSHes; the decompiler found " + purge.get(e.getKey()) / 4 + ")");
              stackFixed++;
              if (apply) {
                HighFunctionDBUtil.writeOverride(f, e.getKey(), signature(kinds.get(e.getKey()).equals("thiscall"),
                    e.getValue() / 4));
                written++;
              }
            }
          }
        }
        if (bad != null) {
          stackBad++;
          w.println("# stack " + f.getEntryPoint() + " " + f.getName() + ": " + bad);
        }
        for (String l : lines) w.println(l);
      }
      // a callee-pops function whose prototype's stack parameters differ from its RET n: compiled from C, its
      // callers and itself would disagree about the stack
      int protoBad = 0;
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal()) continue;
        String cc = f.getCallingConventionName();
        if (!"__stdcall".equals(cc) && !"__thiscall".equals(cc)) continue;
        int purgeSize = f.getStackPurgeSize();
        if (purgeSize == Function.UNKNOWN_STACK_DEPTH_CHANGE || purgeSize == Function.INVALID_STACK_DEPTH_CHANGE) continue;
        int bytes = 0;
        for (var par : f.getParameters()) if (par.isStackVariable()) bytes += (par.getLength() + 3) & ~3;
        if (bytes != purgeSize) {
          protoBad++;
          w.println("# prototype " + f.getEntryPoint() + " " + f.getName() + " " + cc + ": stack parameters " + bytes
              + " bytes, RET " + purgeSize);
        }
      }
      println("IndirectCalls: prototypes whose stack parameters differ from their RET n: " + protoBad);
      String sum = String.format("IndirectCalls: cdecl %d, thiscall %d, stdcall %d, without parameters %d, kept %d, "
          + "ECX unsure %d; overrides written %d, removed (caller pops) %d; calls fixed by the PUSHes %d, functions whose "
          + "stack still does not add up %d",
          count[0], count[1], count[2], count[3], count[4], count[5], written, removed, stackFixed, stackBad);
      w.println("# " + sum);
      println(sum);
    }
    dec.dispose();
  }

  /** ECX just before ins: "set" (written, not by a call), "pushed" (written, then pushed: an argument),
   *  "entry" (unchanged since the function's entry), "killed" (a call came after the last write), "mixed"
   *  (paths differ), "?" (too far). */
  private String ecxBefore(Function f, Instruction ins, int depth, java.util.Set<Address> seen) {
    if (!seen.add(ins.getAddress())) return "loop";
    if (depth > 60) return "?";
    java.util.List<Instruction> preds = new java.util.ArrayList<>();
    Instruction prev = ins.getPrevious();
    if (prev != null && f.getBody().contains(prev.getAddress()) && prev.getFallThrough() != null
        && prev.getFallThrough().equals(ins.getAddress())) {
      preds.add(prev);
    }
    for (var ref : currentProgram.getReferenceManager().getReferencesTo(ins.getAddress())) {
      if (!ref.getReferenceType().isJump()) continue;
      Instruction j = getInstructionAt(ref.getFromAddress());
      if (j != null && f.getBody().contains(j.getAddress())) preds.add(j);
    }
    if (preds.isEmpty()) return ins.getAddress().equals(f.getEntryPoint()) ? "entry" : "?";
    String state = null;
    for (Instruction p : preds) {
      String s;
      if (p.getFlowType().isCall()) {
        s = "killed";
      } else if (writes(p, ecx)) {
        s = "set";
      } else {
        s = ecxBefore(f, p, depth + 1, seen);
        if (p.getMnemonicString().equals("PUSH") && ecx.equals(p.getRegister(0)) && s.equals("set")) s = "pushed";
      }
      if (s.equals("loop")) continue;
      state = state == null || state.equals(s) ? s : "mixed";
    }
    return state == null ? "loop" : state;
  }

  /** Follows ESP through f (depth = bytes pushed since the entry) with the callees' purges (direct calls: the
   *  callee's own, indirect ones: purge) and returns where it does not add up (a RET not at depth 0, two
   *  paths meeting at different depths), or null. Frames: MOV EBP,ESP / MOV ESP,EBP / LEAVE; __chkstk. */
  private String stackCheck(Function f, Map<Address, Integer> purge) {
    Map<Address, Integer> depthAt = new HashMap<>();
    java.util.ArrayDeque<Object[]> work = new java.util.ArrayDeque<>();
    work.add(new Object[] {f.getEntryPoint(), 0, null});
    Register ebp = currentProgram.getRegister("EBP"), eax = currentProgram.getRegister("EAX");
    int steps = 0;
    while (!work.isEmpty()) {
      if (++steps > 100000) return "too long";
      Object[] w = work.poll();
      Address a = (Address) w[0];
      int depth = (Integer) w[1];
      Integer frame = (Integer) w[2];
      Long lastEax = null;
      while (a != null && f.getBody().contains(a)) {
        Integer known = depthAt.get(a);
        if (known != null) {
          if (known != depth) return "at " + a + " depth " + depth + " and " + known;
          break;
        }
        depthAt.put(a, depth);
        Instruction ins = getInstructionAt(a);
        if (ins == null) break;
        String m = ins.getMnemonicString();
        Register r0 = ins.getRegister(0);
        Scalar s1 = ins.getNumOperands() > 1 ? ins.getScalar(1) : null;
        if (m.equals("PUSH")) depth += 4;
        else if (m.equals("POP")) depth -= 4;
        else if (m.equals("PUSHAD")) depth += 32;
        else if (m.equals("POPAD")) depth -= 32;
        else if (m.equals("PUSHFD")) depth += 4;
        else if (m.equals("POPFD")) depth -= 4;
        else if (m.equals("SUB") && esp.equals(r0) && s1 != null) depth += (int) s1.getValue();
        else if (m.equals("ADD") && esp.equals(r0) && s1 != null) depth -= (int) s1.getValue();
        else if (m.equals("MOV") && ebp.equals(r0) && esp.equals(ins.getRegister(1))) frame = depth;
        else if (m.equals("MOV") && esp.equals(r0) && ebp.equals(ins.getRegister(1))) {
          if (frame == null) return "MOV ESP,EBP without a frame at " + a;
          depth = frame;
        } else if (m.equals("LEAVE")) {
          if (frame == null) return "LEAVE without a frame at " + a;
          depth = frame - 4;
        } else if (m.equals("MOV") && eax.equals(r0) && s1 != null) lastEax = s1.getValue();
        else if (esp.equals(r0) && !m.equals("CMP") && !m.equals("TEST")) return "ESP changed by " + ins + " at " + a;
        if (ins.getFlowType().isCall()) {
          int p = 0;
          if (purge.containsKey(a)) {
            p = purge.get(a);
          } else {
            Function callee = null;
            for (Address t : ins.getFlows()) callee = getFunctionAt(t);
            if (callee == null) {
              for (var ref : ins.getReferencesFrom()) {
                if (ref.getReferenceType().isCall() || ref.getReferenceType().isData()) {
                  var sym = currentProgram.getSymbolTable().getPrimarySymbol(ref.getToAddress());
                  if (sym != null && sym.isExternal()) callee = (Function) sym.getObject();
                  else if (sym != null) {
                    var d = getDataAt(ref.getToAddress());
                    if (d != null && d.getValue() instanceof Address && getSymbolAt((Address) d.getValue()) != null
                        && getSymbolAt((Address) d.getValue()).isExternal()) {
                      callee = (Function) getSymbolAt((Address) d.getValue()).getObject();
                    }
                  }
                }
              }
            }
            if (callee == null) callee = importCalled(f, ins);
            while (callee != null && callee.isThunk()) callee = callee.getThunkedFunction(false);
            if (callee == null) return "unknown callee at " + a;
            if (callee.getName().equals("__chkstk")) {
              if (lastEax == null) return "__chkstk without MOV EAX at " + a;
              p = -(int) (long) lastEax;
            } else {
              p = callee.getStackPurgeSize();
              if (p == Function.UNKNOWN_STACK_DEPTH_CHANGE || p == Function.INVALID_STACK_DEPTH_CHANGE) {
                String cc = callee.getCallingConventionName();
                p = 0;
                if ("__stdcall".equals(cc) || "__thiscall".equals(cc)) {
                  for (var par : callee.getParameters()) if (par.isStackVariable()) p += (par.getLength() + 3) & ~3;
                }
              }
            }
            if (callee.hasNoReturn()) break;
          }
          depth -= p;
        }
        if (m.equals("RET")) {
          if (depth != 0) return "RET at " + a + " depth " + depth;
          break;
        }
        var flow = ins.getFlowType();
        if (flow.isJump()) {
          for (Address t : ins.getFlows()) {
            if (f.getBody().contains(t)) work.add(new Object[] {t, depth, frame});
          }
          if (flow.isConditional()) {
            a = ins.getFallThrough();
            continue;
          }
          if (ins.getFlows().length == 0 || !f.getBody().contains(ins.getFlows()[0])) {
            if (depth != 0 && ins.getFlows().length > 0) return "JMP out at " + a + " depth " + depth;
          }
          break;
        }
        if (flow.isTerminal()) break;
        a = ins.getFallThrough();
      }
    }
    return null;
  }

  /** The caller's cleanup after a call: ADD ESP,n right after it or after up to three instructions that neither
   *  change ESP nor leave the block; -1 if there is none. */
  private int cleanupAfter(Instruction call) {
    Instruction next = call.getNext();
    for (int k = 0; k < 4 && next != null; k++, next = next.getNext()) {
      String m = next.getMnemonicString();
      if (m.equals("ADD") && esp.equals(next.getRegister(0)) && next.getScalar(1) != null) {
        return (int) next.getScalar(1).getValue();
      }
      if (!next.getFlowType().isFallthrough() || m.startsWith("PUSH") || m.startsWith("POP") || m.equals("LEAVE")
          || currentProgram.getReferenceManager().getReferenceCountTo(next.getAddress()) > 0) {
        return -1;
      }
      for (Object o : next.getResultObjects()) {
        if (o instanceof Register && ((Register) o).getBaseRegister().equals(esp.getBaseRegister())) return -1;
      }
    }
    return -1;
  }

  /** An import called through its IAT slot: CALL [slot], or MOV reg,[slot] earlier in the block and CALL reg
   *  (MainWindowProc keeps imports in EDI and ESI); null if it is none. */
  private Function importCalled(Function f, Instruction call) {
    java.util.List<Address> slots = new java.util.ArrayList<>();
    Register r = call.getRegister(0);
    if (r == null) {
      if (call.getNumOperands() > 0 && call.getAddress(0) != null) slots.add(call.getAddress(0));
      for (var ref : call.getReferencesFrom()) slots.add(ref.getToAddress());
    } else {
      for (Instruction p = call.getPrevious(); p != null && f.getBody().contains(p.getAddress()); p = p.getPrevious()) {
        if (p.getFlowType().isCall() && !java.util.Set.of("EBX", "ESI", "EDI", "EBP").contains(r.getName())) return null;
        boolean writes = false;
        for (Object o : p.getResultObjects()) if (o instanceof Register && ((Register) o).getBaseRegister().equals(r.getBaseRegister())) writes = true;
        if (!writes) continue;
        if (!p.getMnemonicString().equals("MOV")) return null;
        if (p.getNumOperands() > 1 && p.getAddress(1) != null) slots.add(p.getAddress(1));
        for (var ref : p.getReferencesFrom()) slots.add(ref.getToAddress());
        break;
      }
    }
    for (Address slot : slots) {
      for (var ref : currentProgram.getReferenceManager().getReferencesFrom(slot)) {
        if (ref.isExternalReference()) {
          var loc = ((ghidra.program.model.symbol.ExternalReference) ref).getExternalLocation();
          if (loc != null && loc.getFunction() != null) return loc.getFunction();
        }
      }
    }
    return null;
  }

  /** How many of EBX, ESI, EDI, EBP the function pops right before a RET (its prologue saved them). */
  private int epilogueSaves(Function f) {
    int most = 0;
    for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
      if (!ins.getMnemonicString().equals("RET")) continue;
      int n = 0;
      Instruction p = ins.getPrevious();
      while (p != null && (p.getMnemonicString().equals("POP") || p.getMnemonicString().equals("ADD")
          || p.getMnemonicString().equals("LEAVE") || p.getMnemonicString().equals("MOV"))) {
        if (p.getMnemonicString().equals("POP") && p.getRegister(0) != null
            && java.util.Set.of("EBX", "ESI", "EDI", "EBP").contains(p.getRegister(0).getName())) n++;
        p = p.getPrevious();
      }
      most = Math.max(most, n);
    }
    return most;
  }

  private boolean writes(Instruction ins, Register r) {
    for (Object o : ins.getResultObjects()) {
      if (o instanceof Register && ((Register) o).getBaseRegister().equals(r.getBaseRegister())) return true;
    }
    return false;
  }

  /** int __thiscall (void *this, int p0, ...) or int __stdcall (int p0, ...). */
  private FunctionDefinitionDataType signature(boolean thiscall, int params) throws Exception {
    FunctionDefinitionDataType fd = new FunctionDefinitionDataType("call");
    int first = thiscall ? 1 : 0;
    ParameterDefinition[] args = new ParameterDefinition[params + first];
    if (thiscall) args[0] = new ParameterDefinitionImpl("this", new PointerDataType(VoidDataType.dataType), null);
    for (int i = 0; i < params; i++) args[first + i] = new ParameterDefinitionImpl("p" + i, IntegerDataType.dataType, null);
    fd.setArguments(args);
    fd.setReturnType(IntegerDataType.dataType);
    fd.setCallingConvention(thiscall ? "__thiscall" : "__stdcall");
    return fd;
  }
}

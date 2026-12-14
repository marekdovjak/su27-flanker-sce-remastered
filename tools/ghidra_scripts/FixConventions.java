// Decompilation project, phase 1: calling conventions Ghidra guessed in a way that reads badly.
// Arguments: <outfile> [apply]
//   1. A __fastcall function whose only parameter is ECX is, in this MSVC 4.2 C++ program, a
//      method: __thiscall with no stack parameters. Both pass ECX and clean the stack the same
//      way, so the change does not alter what the code does; the decompiler then shows `this`.
//   2. A __fastcall function with ECX and EDX parameters whose EDX is not really read: Ghidra took
//      EDX for a parameter because the function saves it (PUSH EDX in hand-written code) or passes
//      it on to another such function (Sin, Cos, Dot14 were __fastcall too, so their callers looked
//      as if they took EDX). The script follows the code from the entry and asks, for ECX and EDX,
//      whether a path reads the register before it is written (a PUSH of it is a save, not a read;
//      a CALL reads ECX for a __thiscall callee, and ECX or EDX for a __fastcall callee whose ECX or
//      EDX is real; a CALL kills both). It repeats until nothing changes. A function that does not read
//      EDX loses that parameter: with ECX read it becomes __thiscall, else __cdecl (__stdcall if it
//      cleans the stack); its stack parameters stay, an undefined8 result (EDX:EAX, only because of
//      the EDX pass-through) becomes undefined4. Functions that do read EDX are left alone: hand-written
//      register routines (the math library's ..._reg get their conventions from the names file).
//   3. (2026-12-13, phase 5) MSVC's C++ funclets: a piece of code without a frame of its own that works in its
//      caller's frame through EBP (MOV ECX,[EBP-0x10]; ADD ECX,0xB7; JMP member_destructor). The caller CALLs it
//      on the normal path (a destructor's members, a local's destructor at the end of its scope) and the C++
//      exception tables point to it for unwinding. As a function of its own the decompiler shows it reading an
//      unknown EBP (unaff_EBP), which compiled would be garbage: it is made inline, so the decompiler puts its
//      body into the callers with their own locals. Pieces that end the frame (LEAVE, MOV ESP,EBP) are shared
//      epilogues instead: those are joined to their function with "u" lines of the names file (listed here).
//   4. (after 3) A function whose path from the entry reads ECX before writing it and whose convention passes no
//      ECX (__cdecl, __stdcall, or none yet: the destructors pass 3 gave a function of their own) and that pops its own stack parameters (or has none) is a method: __thiscall,
//      keeping its stack parameters. Such destructors stored ECX for their funclets only, so the analysis
//      never saw ECX read.
//   5. An 8-byte result (EDX:EAX) that no caller reads the EDX of (Transform_facing: the decompiler showed
//      CONCAT44(extraout_EDX, x), a leftover EDX) becomes 4 bytes. A RET right after the call counts as a read.
//   Without "apply" it only lists. With "apply" (and tools\re.ps1 -Write) it changes them.
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.Undefined4DataType;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Function.FunctionUpdateType;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.Parameter;
import ghidra.program.model.listing.ReturnParameterImpl;
import ghidra.program.model.symbol.SourceType;

public class FixConventions extends GhidraScript {
  private Register ecx, edx;
  private Set<Function> candidates = new HashSet<>();  // pass 2: __fastcall with ECX and EDX parameters
  private Set<Function> realEdx = new HashSet<>();     // of those, the ones that really read EDX
  private Set<Function> realEcx = new HashSet<>();     // and the ones that really read ECX

  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    boolean apply = a.length > 1 && a[1].equals("apply");
    ecx = currentProgram.getRegister("ECX");
    edx = currentProgram.getRegister("EDX");
    int changed = 0, found = 0;
    try (PrintWriter w = new PrintWriter(new File(a[0]), "UTF-8")) {
      // pass 1: only ECX
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal()) continue;
        if (!"__fastcall".equals(f.getCallingConventionName())) continue;
        if (f.getParameterCount() != 1) continue;
        Parameter p = f.getParameter(0);
        if (!p.isRegisterVariable() || !p.getRegister().getName().equals("ECX")) continue;
        found++;
        w.printf("this %s %s%n", f.getEntryPoint(), f.getPrototypeString(false, false));
        if (!apply) continue;
        f.updateFunction("__thiscall", f.getReturn(), new ArrayList<Parameter>(),
            FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.ANALYSIS);
        changed++;
      }
      // pass 2: ECX and EDX
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal()) continue;
        if (!"__fastcall".equals(f.getCallingConventionName())) continue;
        if (f.getParameterCount() < 2) continue;
        if (!isReg(f.getParameter(0), ecx) || !isReg(f.getParameter(1), edx)) continue;
        candidates.add(f);
      }
      boolean more = true;
      while (more) {
        more = false;
        for (Function f : candidates) {
          if (!realEdx.contains(f) && reads(f, edx)) { realEdx.add(f); more = true; }
          if (!realEcx.contains(f) && reads(f, ecx)) { realEcx.add(f); more = true; }
        }
      }
      List<Function> sorted = new ArrayList<>(candidates);
      sorted.sort((x, y) -> x.getEntryPoint().compareTo(y.getEntryPoint()));
      for (Function f : sorted) {
        if (realEdx.contains(f)) {
          w.printf("keep %s %s%n", f.getEntryPoint(), f.getPrototypeString(false, false));
          continue;
        }
        boolean self = realEcx.contains(f);
        String conv = self ? "__thiscall" : f.getStackPurgeSize() > 0 ? "__stdcall" : "__cdecl";
        // with DYNAMIC_STORAGE_ALL_PARAMS the list includes __thiscall's "this" (the old ECX parameter)
        List<Parameter> stack = new ArrayList<>();
        if (self) stack.add(f.getParameter(0));
        for (int i = 2; i < f.getParameterCount(); i++) stack.add(f.getParameter(i));
        Parameter ret = f.getReturn();
        DataType rt = ret.getDataType();
        if (rt.getLength() == 8 && rt.getName().startsWith("undefined")) {
          ret = new ReturnParameterImpl(Undefined4DataType.dataType, currentProgram);
        }
        found++;
        w.printf("%s %s %s%n", conv, f.getEntryPoint(), f.getPrototypeString(false, false));
        if (!apply) continue;
        f.updateFunction(conv, ret, stack, FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.ANALYSIS);
        changed++;
      }
      // pass 3: the funclets in their caller's frame
      Register ebp = currentProgram.getRegister("EBP"), esp = currentProgram.getRegister("ESP");
      int inlined = 0, epilogues = 0;
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal()) continue;
        Instruction first = getInstructionAt(f.getEntryPoint());
        if (first == null || (first.getMnemonicString().equals("PUSH") && same(first.getOpObjects(0), ebp))) continue;
        // EBP read in the first instructions, before anything sets it (0x44627B: PUSH 0x446340; MOV EAX,[EBP-0x10])
        boolean usesEbp = false;
        Instruction in0 = first;
        for (int k = 0; k < 4 && in0 != null && f.getBody().contains(in0.getAddress()) && !usesEbp; k++, in0 = in0.getNext()) {
          boolean sets = false;
          for (Object o : in0.getResultObjects()) if (same(o, ebp)) sets = true;
          if (sets || (in0.getMnemonicString().equals("PUSH") && same(in0.getOpObjects(0), ebp))) break;
          for (int i = 0; i < in0.getNumOperands(); i++) {
            if (!ghidra.program.model.lang.OperandType.isDynamic(in0.getOperandType(i))) continue;  // [EBP+x] only
            for (Object o : in0.getOpObjects(i)) if (same(o, ebp)) usesEbp = true;
          }
          if (!in0.getFlowType().isFallthrough()) break;
        }
        if (!usesEbp) continue;
        // a funclet that jumps to a destructor no function starts at took that code into its body: the target gets
        // a function of its own first (0x415491: MOV ECX,[EBP-0x10]; JMP 0x4154A0)
        for (Instruction in : currentProgram.getListing().getInstructions(f.getBody(), true)) {
          if (!in.getFlowType().isJump() || in.getFlowType().isConditional() || in.getFlows().length != 1) continue;
          Address t = in.getFlows()[0];
          if (!f.getBody().contains(t) || t.equals(f.getEntryPoint())) continue;
          Instruction ti = getInstructionAt(t);
          if (ti == null || !ti.getMnemonicString().equals("MOV") || getFunctionAt(t) != null) continue;
          // the target is a function's start when it sets up a frame of its own within its first instructions
          boolean frame = false;
          Instruction p = ti;
          for (int k = 0; k < 4 && p != null; k++, p = p.getNext()) {
            if (p.getMnemonicString().equals("MOV") && ebp.equals(p.getRegister(0)) && esp.equals(p.getRegister(1))) frame = true;
          }
          if (!frame) continue;
          w.printf("target %s of %s: a function of its own%n", t, f.getEntryPoint());
          if (apply) {
            f.setBody(new ghidra.program.model.address.AddressSet(f.getEntryPoint(), in.getMaxAddress()));
            createFunction(t, null);
            ghidra.app.cmd.function.CreateFunctionCmd.fixupFunctionBody(currentProgram, f, monitor);
          }
        }
        // its tail JMP to a function is a call and a return (as the shared-return analysis marks the others): else
        // the decompiler, inlining the funclet, follows the JMP into the destructor's prologue (register0x00000010)
        for (Instruction in : currentProgram.getListing().getInstructions(f.getBody(), true)) {
          if (!in.getFlowType().isJump() || in.getFlowType().isConditional() || in.getFlows().length != 1) continue;
          if (getFunctionAt(in.getFlows()[0]) == null || in.getFlowOverride() != ghidra.program.model.listing.FlowOverride.NONE) continue;
          w.printf("tail call %s in %s%n", in.getAddress(), f.getEntryPoint());
          if (apply) in.setFlowOverride(ghidra.program.model.listing.FlowOverride.CALL_RETURN);
        }
        boolean ownFrame = false, endsFrame = false;
        for (Instruction in : currentProgram.getListing().getInstructions(f.getBody(), true)) {
          String m = in.getMnemonicString();
          if (m.equals("MOV") && ebp.equals(in.getRegister(0)) && esp.equals(in.getRegister(1))) ownFrame = true;
          if (m.equals("LEAVE") || (m.equals("MOV") && esp.equals(in.getRegister(0)) && ebp.equals(in.getRegister(1)))) {
            endsFrame = true;
          }
        }
        if (ownFrame) continue;
        if (endsFrame) {
          Set<String> from = new java.util.TreeSet<>();
          for (var r : getReferencesTo(f.getEntryPoint())) {
            Function c = getFunctionContaining(r.getFromAddress());
            from.add(c == null ? "?" : c.getEntryPoint().toString());
          }
          w.printf("epilogue %s %s (u line: from %s)%n", f.getEntryPoint(), f.getName(), from);
          epilogues++;
          continue;
        }
        if (f.isInline()) continue;
        w.printf("inline %s %s%n", f.getEntryPoint(), f.getName());
        inlined++;
        if (apply) f.setInline(true);
      }
      // pass 4: ECX read at the entry of a function whose convention has no ECX
      int methods = 0;
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal() || f.isInline()) continue;
        String c = f.getCallingConventionName();
        if (!"__cdecl".equals(c) && !"__stdcall".equals(c) && !"unknown".equals(c) && !"default".equals(c)) continue;
        int stack = 0;
        for (Parameter p : f.getParameters()) if (p.isStackVariable()) stack += (p.getLength() + 3) & ~3;
        if (stack > 0 && f.getStackPurgeSize() != stack) continue;  // the caller pops: not a method
        if (!reads(f, ecx)) continue;
        // with DYNAMIC_STORAGE_ALL_PARAMS the list starts with __thiscall's "this" (ECX), then the stack ones
        List<Parameter> params = new ArrayList<>();
        params.add(new ghidra.program.model.listing.ParameterImpl("this",
            new ghidra.program.model.data.PointerDataType(ghidra.program.model.data.VoidDataType.dataType), currentProgram));
        for (Parameter p : f.getParameters()) params.add(p);
        w.printf("thiscall %s %s%n", f.getEntryPoint(), f.getPrototypeString(false, false));
        methods++;
        if (!apply) continue;
        f.updateFunction("__thiscall", f.getReturn(), params, FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true,
            f.getSignatureSource());
      }
      // pass 5: an 8-byte result (EDX:EAX) that no caller reads the EDX of: 4 bytes (the decompiler then shows no
      // CONCAT44(extraout_EDX, x) of a leftover EDX). Called through a pointer only: no caller to ask, left alone.
      int results = 0;
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (f.isThunk() || f.isExternal() || f.getReturnType().getLength() != 8) continue;
        String rn = f.getReturnType().getName();
        if (rn.startsWith("double") || rn.startsWith("float")) continue;
        int calls = 0;
        boolean used = false;
        for (var r : getReferencesTo(f.getEntryPoint())) {
          if (!r.getReferenceType().isCall()) continue;
          Instruction call = getInstructionAt(r.getFromAddress());
          Function caller = getFunctionContaining(r.getFromAddress());
          if (call == null || caller == null || call.getFallThrough() == null) continue;
          calls++;
          if (readsAfter(caller, call.getFallThrough(), edx)) used = true;
        }
        if (calls == 0 || used) continue;
        w.printf("result4 %s %s%n", f.getEntryPoint(), f.getPrototypeString(false, false));
        results++;
        if (apply) f.setReturnType(Undefined4DataType.dataType, f.getSignatureSource());
      }
      w.printf("candidates %d, changed %d, register routines kept %d; funclets inline %d, shared epilogues %d, "
          + "methods by ECX %d, 8-byte results made 4 %d%n", found, changed, realEdx.size(), inlined, epilogues, methods,
          results);
      println(String.format("FixConventions: candidates %d, changed %d, register routines kept %d; funclets inline %d, "
          + "shared epilogues %d, methods by ECX %d, 8-byte results made 4 %d", found, changed, realEdx.size(), inlined,
          epilogues, methods, results));
    }
  }

  private static boolean isReg(Parameter p, Register r) {
    return p.isRegisterVariable() && p.getRegister().getBaseRegister().equals(r);
  }

  private static boolean same(Object[] o, Register r) {
    return o.length == 1 && o[0] instanceof Register && ((Register) o[0]).getBaseRegister().equals(r);
  }

  private static boolean same(Object o, Register r) {
    return o instanceof Register && ((Register) o).getBaseRegister().equals(r);
  }

  /** Does a path in f from at read r before it is written (a call kills it)? */
  private boolean readsAfter(Function f, Address start, Register r) {
    Set<Address> seen = new HashSet<>();
    ArrayDeque<Address> todo = new ArrayDeque<>();
    todo.add(start);
    while (!todo.isEmpty()) {
      Address at = todo.poll();
      if (!seen.add(at) || !f.getBody().contains(at)) continue;
      Instruction in = getInstructionAt(at);
      if (in == null) continue;
      if (in.getFlowType().isCall()) continue;  // EDX killed by the call (no caller keeps a 64-bit result across one)
      if (in.getMnemonicString().equals("PUSH") && same(in.getOpObjects(0), r)) return true;  // passed on
      if ((in.getMnemonicString().equals("XOR") || in.getMnemonicString().equals("SUB")) && in.getNumOperands() == 2
          && same(in.getOpObjects(0), r) && same(in.getOpObjects(1), r)) continue;
      for (Object o : in.getInputObjects()) if (same(o, r)) return true;
      boolean written = false;
      for (Object o : in.getResultObjects()) if (same(o, r)) written = true;
      if (written || in.getFlowType().isTerminal()) {
        // a RET passes EDX:EAX on to the caller's caller: count it as read (the caller returns 64 bits too)
        if (!written && in.getMnemonicString().equals("RET")) return true;
        continue;
      }
      for (Address t : in.getFlows()) todo.add(t);
      if (in.hasFallthrough()) todo.add(in.getFallThrough());
    }
    return false;
  }

  /** Does a path from the entry read r before it is written? */
  private boolean reads(Function f, Register r) {
    Set<Address> seen = new HashSet<>();
    ArrayDeque<Address> todo = new ArrayDeque<>();
    todo.add(f.getEntryPoint());
    while (!todo.isEmpty()) {
      Address at = todo.poll();
      if (!seen.add(at) || !f.getBody().contains(at)) continue;
      Instruction in = getInstructionAt(at);
      if (in == null) continue;
      String m = in.getMnemonicString();
      boolean call = in.getFlowType().isCall(), written = false;
      if (call) {
        Address[] to = in.getFlows();
        Function g = to.length == 1 ? getFunctionAt(to[0]) : null;
        if (g != null) {
          String c = g.getCallingConventionName();
          if (r.equals(ecx) && "__thiscall".equals(c)) return true;
          if (r.equals(ecx) && "__fastcall".equals(c) && (!candidates.contains(g) || realEcx.contains(g))) return true;
          if (r.equals(edx) && "__fastcall".equals(c) && (!candidates.contains(g) || realEdx.contains(g))) return true;
        }
        written = true;  // a call kills ECX and EDX
      } else if (m.equals("PUSH")) {
        // a save, not a read
      } else if ((m.equals("XOR") || m.equals("SUB")) && in.getNumOperands() == 2
          && same(in.getOpObjects(0), r) && same(in.getOpObjects(1), r)) {
        written = true;  // XOR EDX,EDX
      } else {
        for (Object o : in.getInputObjects()) if (same(o, r)) return true;
        for (Object o : in.getResultObjects()) if (same(o, r)) written = true;
      }
      if (written || in.getFlowType().isTerminal()) continue;
      if (!call) for (Address t : in.getFlows()) todo.add(t);
      if (in.hasFallthrough()) todo.add(in.getFallThrough());
    }
    return false;
  }
}

// Decompilation project, phase 1: functions Ghidra's analysis missed.
// Arguments: <outfile> [create]
//   Without "create" it only reports. Sources of candidates:
//   1. pointers: every relocation (.reloc marks each absolute address in the EXE) whose
//      value points into .text, outside any function (vtables, tables of function
//      pointers, callbacks); only targets that look like a function start count:
//      16-byte aligned or behind padding/ret; pointers kept in .text itself are jump
//      tables of switches and are skipped;
//   2. orphans: runs of instructions outside any function that start 16-byte aligned
//      behind padding (CC, 90) or a ret.
//   With "create" (and tools\re.ps1 -Write) it disassembles and creates them, then runs
//   the auto-analysis on the changes. Repeats until nothing new is found (at most 5 rounds).
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.Iterator;
import java.util.TreeMap;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.reloc.Relocation;

public class FindMissedFunctions extends GhidraScript {
  private MemoryBlock text;
  private Memory mem;

  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    boolean create = a.length > 1 && a[1].equals("create");
    mem = currentProgram.getMemory();
    text = mem.getBlock(".text");
    try (PrintWriter w = new PrintWriter(new File(a[0]), "UTF-8")) {
      for (int round = 1; round <= 5; round++) {
        TreeMap<Address, String> found = candidates();
        w.printf("round %d: %d candidates%n", round, found.size());
        for (var e : found.entrySet()) w.printf("  %s %s%n", e.getKey(), e.getValue());
        if (!create || found.isEmpty()) break;
        int made = 0;
        for (Address at : found.keySet()) {
          if (getFunctionContaining(at) != null) continue;  // swallowed by one made this round
          if (getInstructionAt(at) == null && !disassemble(at)) {
            w.printf("  cannot disassemble %s%n", at);
            continue;
          }
          if (createFunction(at, null) != null) made++;
          else w.printf("  cannot create %s%n", at);
        }
        w.printf("round %d: %d functions created%n", round, made);
        analyzeChanges(currentProgram);
        if (made == 0) break;
      }
    }
  }

  private boolean inText(Address x) {
    return x != null && text.contains(x);
  }

  private boolean looksLikeStart(Address x) throws Exception {
    return (x.getOffset() & 0xF) == 0 || behindPadding(x);
  }

  private boolean behindPadding(Address x) throws Exception {
    byte b = mem.getByte(x.subtract(1));
    if (b == (byte) 0xCC || b == (byte) 0x90 || b == (byte) 0xC3) return true;
    // ret imm16
    return mem.getByte(x.subtract(3)) == (byte) 0xC2;
  }

  private TreeMap<Address, String> candidates() throws Exception {
    TreeMap<Address, String> found = new TreeMap<>();
    // 1. pointers from the relocation table
    Iterator<Relocation> it = currentProgram.getRelocationTable().getRelocations();
    while (it.hasNext()) {
      Relocation r = it.next();
      Address from = r.getAddress();
      Address to;
      try {
        to = toAddr(mem.getInt(from) & 0xFFFFFFFFL);
      } catch (Exception e) {
        continue;
      }
      if (!inText(to) || getFunctionContaining(to) != null) continue;
      // an absolute operand inside an instruction is a pointer too (push offset callback)
      Instruction fi = getInstructionContaining(from);
      boolean fromCode = fi != null;
      // a pointer stored in .text outside any instruction is a jump table: its targets are the
      // cases of a switch inside a function, not functions
      if (!fromCode && inText(from)) continue;
      if (!looksLikeStart(to)) continue;
      // inside an existing instruction that is not its start: not a function
      Instruction ti = getInstructionContaining(to);
      if (ti != null && !ti.getAddress().equals(to)) continue;
      found.putIfAbsent(to, "pointer from " + from + (fromCode ? " (code)" : ""));
    }
    // 2. orphan instruction runs
    AddressSet textSet = new AddressSet(text.getStart(), text.getEnd());
    InstructionIterator ii = currentProgram.getListing().getInstructions(textSet, true);
    Address prevEnd = null;
    while (ii.hasNext()) {
      Instruction ins = ii.next();
      Address at = ins.getAddress();
      boolean orphan = getFunctionContaining(at) == null;
      boolean runStart = prevEnd == null || !prevEnd.equals(at);
      if (orphan && runStart && (at.getOffset() & 0xF) == 0 && behindPadding(at)) {
        found.putIfAbsent(at, "orphan code");
      }
      prevEnd = orphan ? at.add(ins.getLength()) : null;
    }
    return found;
  }
}

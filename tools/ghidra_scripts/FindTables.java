// Phase 7: find the function-pointer tables ("drivers") of the renderer.
// For every function in the address range given as arguments 2 and 3 (hex),
// lists what refers to its entry point (data tables or code that stores the
// pointer), then dumps every data block that holds several such pointers,
// together with the neighbouring pointers (the other driver's functions).
// Writes <outdir>\tables.txt.
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.*;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.symbol.Reference;

public class FindTables extends GhidraScript {
  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    File out = new File(a.length > 0 ? a[0] : "re/out");
    Address lo = toAddr(a.length > 1 ? a[1] : "0043d500");
    Address hi = toAddr(a.length > 2 ? a[2] : "00440900");
    Memory mem = currentProgram.getMemory();
    TreeSet<Address> tableSlots = new TreeSet<>();

    try (PrintWriter w = new PrintWriter(new File(out, "tables.txt"), "UTF-8")) {
      w.println("== references to functions in " + lo + ".." + hi);
      for (Function f : currentProgram.getFunctionManager().getFunctions(lo, true)) {
        if (f.getEntryPoint().compareTo(hi) > 0) break;
        w.println(f.getEntryPoint() + " " + f.getName());
        for (Reference r : getReferencesTo(f.getEntryPoint())) {
          Address from = r.getFromAddress();
          Instruction ins = getInstructionAt(from);
          Function in = getFunctionContaining(from);
          w.println("    from " + from + " " + r.getReferenceType() + (ins != null ? "  " + ins : "  [data]")
              + (in != null ? "  in " + in.getName() : ""));
          if (ins == null) tableSlots.add(from);
        }
      }
      // also scan all initialized memory for raw pointers into the range
      w.println();
      w.println("== raw pointers to the range in memory");
      for (var block : mem.getBlocks()) {
        if (!block.isInitialized() || block.isExecute()) continue;
        for (Address p = block.getStart(); p.compareTo(block.getEnd().subtract(3)) <= 0; p = p.add(4)) {
          long v = mem.getInt(p) & 0xffffffffL;
          if (v >= lo.getOffset() && v <= hi.getOffset()) tableSlots.add(p);
        }
      }
      // group slots into tables and print neighbours
      w.println();
      w.println("== tables (pointer runs around the slots)");
      Address shownTo = null;
      for (Address s : tableSlots) {
        if (shownTo != null && s.compareTo(shownTo) <= 0) continue;
        Address start = s;
        while (isCodePtr(mem, start.subtract(4))) start = start.subtract(4);
        Address end = s;
        while (isCodePtr(mem, end.add(4))) end = end.add(4);
        w.println("table " + start + ".." + end + " (" + ((end.subtract(start)) / 4 + 1) + " entries)");
        for (Address p = start; p.compareTo(end) <= 0; p = p.add(4)) {
          long v = mem.getInt(p) & 0xffffffffL;
          Function f = getFunctionAt(toAddr(v));
          boolean inRange = v >= lo.getOffset() && v <= hi.getOffset();
          w.printf("    %s -> %08x %s%s%n", p, v, f != null ? f.getName() : "?", inRange ? "  [GL]" : "");
        }
        shownTo = end;
      }
    }
    println("FindTables: " + tableSlots.size() + " slots");
  }

  boolean isCodePtr(Memory mem, Address p) {
    try {
      long v = mem.getInt(p) & 0xffffffffL;
      Address t = toAddr(v);
      var b = mem.getBlock(t);
      return b != null && b.isExecute() && getFunctionAt(t) != null;
    } catch (Exception e) {
      return false;
    }
  }
}

// Decompilation project, phase 0: how big the work is.
// Arguments: <outfile> [decompile] [imports] [list] [types]
//   counts functions (named by us / FUN_ / thunks / external), calling conventions,
//   instructions outside any function, undisassembled bytes in .text,
//   with "decompile" also every function's decompile result (slow: minutes),
//   with "imports" every imported function with its library and prototype,
//   with "list" every function: address, convention, size, signature,
//   with "types" every data type: source archive, category, kind, name.
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.Map;
import java.util.TreeMap;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSetView;
import ghidra.program.model.listing.CodeUnit;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

public class Stats extends GhidraScript {
  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    boolean decompile = java.util.Arrays.asList(a).contains("decompile");
    boolean imports = java.util.Arrays.asList(a).contains("imports");
    boolean list = java.util.Arrays.asList(a).contains("list");
    boolean types = java.util.Arrays.asList(a).contains("types");
    MemoryBlock text = currentProgram.getMemory().getBlock(".text");
    AddressSetView textSet = new ghidra.program.model.address.AddressSet(text.getStart(), text.getEnd());

    int total = 0, thunks = 0, defaultNamed = 0, userNamed = 0, importedNamed = 0, analysisNamed = 0;
    long bytesInFunctions = 0;
    Map<String, Integer> conv = new TreeMap<>();
    for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
      total++;
      if (f.isThunk()) thunks++;
      SourceType st = f.getSymbol().getSource();
      if (st == SourceType.DEFAULT) defaultNamed++;
      else if (st == SourceType.USER_DEFINED) userNamed++;
      else if (st == SourceType.IMPORTED) importedNamed++;
      else analysisNamed++;
      conv.merge(f.getCallingConventionName(), 1, Integer::sum);
      bytesInFunctions += f.getBody().intersect(textSet).getNumAddresses();
    }
    int external = 0;
    for (Function f : currentProgram.getFunctionManager().getExternalFunctions()) external++;

    int orphanIns = 0;
    long orphanBytes = 0;
    StringBuilder orphanStarts = new StringBuilder();
    Address lastEnd = null;
    InstructionIterator it = currentProgram.getListing().getInstructions(textSet, true);
    while (it.hasNext()) {
      Instruction ins = it.next();
      if (getFunctionContaining(ins.getAddress()) == null) {
        orphanIns++;
        orphanBytes += ins.getLength();
        if (lastEnd == null || !lastEnd.equals(ins.getAddress())) {
          if (orphanStarts.length() < 4000) orphanStarts.append(ins.getAddress()).append(' ');
        }
        lastEnd = ins.getAddress().add(ins.getLength());
      }
    }

    long undefinedBytes = 0, undefinedNonPad = 0;
    for (CodeUnit cu : currentProgram.getListing().getCodeUnits(textSet, true)) {
      if (cu instanceof ghidra.program.model.listing.Data && !((ghidra.program.model.listing.Data) cu).isDefined()) {
        undefinedBytes += cu.getLength();
        byte b = cu.getByte(0);
        if (b != (byte) 0xCC && b != (byte) 0x90 && b != 0) undefinedNonPad++;
      }
    }

    try (PrintWriter w = new PrintWriter(new File(a[0]), "UTF-8")) {
      w.printf(".text: %s - %s, %d bytes%n", text.getStart(), text.getEnd(), text.getSize());
      w.printf("functions: %d (thunks %d), external (imports): %d%n", total, thunks, external);
      w.printf("  names: default FUN_ %d, user %d, imported %d, analysis %d%n", defaultNamed, userNamed,
          importedNamed, analysisNamed);
      w.printf("  bytes of .text inside functions: %d (%.1f %%)%n", bytesInFunctions,
          100.0 * bytesInFunctions / text.getSize());
      w.println("calling conventions:");
      for (Map.Entry<String, Integer> e : conv.entrySet()) w.printf("  %-14s %d%n", e.getKey(), e.getValue());
      w.printf("instructions outside functions: %d (%d bytes)%n", orphanIns, orphanBytes);
      w.printf("  runs start at: %s%n", orphanStarts);
      w.printf("undefined bytes in .text: %d (not 00/90/CC padding: %d)%n", undefinedBytes, undefinedNonPad);

      if (types) {
        w.println("types:");
        java.util.Iterator<ghidra.program.model.data.DataType> ti = currentProgram.getDataTypeManager().getAllDataTypes();
        java.util.TreeSet<String> rows = new java.util.TreeSet<>();
        while (ti.hasNext()) {
          ghidra.program.model.data.DataType dt = ti.next();
          rows.add(String.format("  %-22s %-28s %-22s %s",
              dt.getSourceArchive() == null ? "-" : dt.getSourceArchive().getName(), dt.getCategoryPath().getPath(),
              dt.getClass().getSimpleName(), dt.getName()));
        }
        for (String r : rows) w.println(r);
      }
      if (list) {
        w.println("functions:");
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
          w.printf("  %s %-12s %6d %s%n", f.getEntryPoint(), f.getCallingConventionName(),
              f.getBody().getNumAddresses(), f.getPrototypeString(false, false));
        }
      }
      if (imports) {
        w.println("imports:");
        for (Function f : currentProgram.getFunctionManager().getExternalFunctions()) {
          w.printf("  %-10s %-14s %s%n", f.getExternalLocation().getLibraryName(),
              f.getSignatureSource(), f.getPrototypeString(false, false));
        }
      }
      if (decompile) {
        DecompInterface dec = new DecompInterface();
        dec.openProgram(currentProgram);
        int ok = 0, fail = 0, warn = 0;
        StringBuilder failed = new StringBuilder();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
          if (f.isThunk() || f.isExternal()) continue;
          DecompileResults r = dec.decompileFunction(f, 60, monitor);
          if (r == null || !r.decompileCompleted()) {
            fail++;
            failed.append(f.getEntryPoint()).append(' ').append(r == null ? "" : r.getErrorMessage().trim())
                .append('\n');
          } else {
            ok++;
            String c = r.getDecompiledFunction().getC();
            if (c.contains("WARNING")) warn++;
          }
        }
        dec.dispose();
        w.printf("decompiled: %d ok (%d with WARNING lines), %d failed%n", ok, warn, fail);
        w.print(failed);
      }
    }
  }
}

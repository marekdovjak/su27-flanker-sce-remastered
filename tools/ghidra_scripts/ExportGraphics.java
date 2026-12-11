// Phase 7: map the graphics layer of FSIM.LBB.
// Writes into the folder given as the first script argument:
//   imports.txt   - every imported function with the game functions calling it
//   functions.txt - every function: address, size, callers, callees
//   decomp\<addr>.c - decompiled C of the functions that call graphics APIs
//                     (OpenGL, StretchDIBits, palette) and of their callers
// Run (see tools\re.ps1):
//   analyzeHeadless <proj> Flanker -process FSIM.LBB -noanalysis
//       -scriptPath tools\ghidra_scripts -postScript ExportGraphics.java <outdir>
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.*;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolType;

public class ExportGraphics extends GhidraScript {

  static final String[] GRAPHICS = {
    "gl", "wgl", "SwapBuffers", "StretchDIBits", "CreateDIBSection", "AnimatePalette", "CreatePalette",
    "RealizePalette", "SelectPalette", "SetDIBColorTable", "BitBlt", "ChoosePixelFormat", "SetPixelFormat"};

  boolean isGraphics(String name) {
    for (String g : GRAPHICS)
      if (name.startsWith(g)) return true;
    return false;
  }

  @Override
  public void run() throws Exception {
    String[] args = getScriptArgs();
    File out = new File(args.length > 0 ? args[0] : "re/out");
    File decompDir = new File(out, "decomp");
    decompDir.mkdirs();

    // imported functions -> calling functions
    TreeMap<String, TreeSet<String>> importCallers = new TreeMap<>();
    Set<Function> graphicsFuncs = new HashSet<>();
    for (Symbol s : currentProgram.getSymbolTable().getExternalSymbols()) {
      if (s.getSymbolType() != SymbolType.FUNCTION && s.getSymbolType() != SymbolType.LABEL) continue;
      String name = s.getName();
      TreeSet<String> callers = importCallers.computeIfAbsent(s.getParentNamespace().getName() + "!" + name,
          k -> new TreeSet<>());
      List<Reference> refs = new ArrayList<>();
      for (Reference r : s.getReferences()) refs.add(r);
      // imports are usually referenced through their IAT pointer
      for (Reference r : s.getReferences())
        for (Reference r2 : getReferencesTo(r.getFromAddress())) refs.add(r2);
      for (Reference r : refs) {
        Function f = getFunctionContaining(r.getFromAddress());
        if (f == null) continue;
        callers.add(f.getEntryPoint() + " " + f.getName());
        if (isGraphics(name)) graphicsFuncs.add(f);
      }
    }
    try (PrintWriter w = new PrintWriter(new File(out, "imports.txt"), "UTF-8")) {
      for (var e : importCallers.entrySet()) {
        w.println(e.getKey() + "  (" + e.getValue().size() + " functions)");
        for (String c : e.getValue()) w.println("    " + c);
      }
    }

    // all functions with call graph
    try (PrintWriter w = new PrintWriter(new File(out, "functions.txt"), "UTF-8")) {
      FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
      while (it.hasNext() && !monitor.isCancelled()) {
        Function f = it.next();
        Set<Function> callers = f.getCallingFunctions(monitor);
        Set<Function> callees = f.getCalledFunctions(monitor);
        w.printf("%s %-24s size=%-6d callers=%-3d callees=%-3d%s%n", f.getEntryPoint(), f.getName(),
            f.getBody().getNumAddresses(), callers.size(), callees.size(), f.isThunk() ? " thunk" : "");
      }
    }

    // decompile graphics functions and their direct callers
    Set<Function> toDecompile = new TreeSet<>(Comparator.comparing(Function::getEntryPoint));
    for (Function f : graphicsFuncs) {
      toDecompile.add(f);
      toDecompile.addAll(f.getCallingFunctions(monitor));
    }
    DecompInterface dec = new DecompInterface();
    dec.openProgram(currentProgram);
    int n = 0;
    for (Function f : toDecompile) {
      if (monitor.isCancelled()) break;
      DecompileResults r = dec.decompileFunction(f, 60, monitor);
      String c = r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// decompile failed: " + r.getErrorMessage();
      try (PrintWriter w = new PrintWriter(new File(decompDir, f.getEntryPoint() + ".c"), "UTF-8")) {
        w.println("// " + f.getName() + " @ " + f.getEntryPoint() + (graphicsFuncs.contains(f) ? " [calls graphics API]" : ""));
        w.print(c);
      }
      n++;
    }
    dec.dispose();
    println("ExportGraphics: " + importCallers.size() + " imports, " + graphicsFuncs.size()
        + " graphics functions, " + n + " decompiled -> " + out.getAbsolutePath());
  }
}

// Decompilation project, phase 1: puts what we know into the Ghidra project.
// Arguments: <names file> [<C types file>]
//   The types file (tools\ghidra_types.h) is parsed first, its types go into the program.
//   The names file (tools\ghidra_names.txt), one entry per line, '#' starts a comment:
//     f <address> <name>                  a function; created if Ghidra has none there
//     f <address> <C prototype>           the same with its signature, e.g. void __cdecl SetDriver(short mode)
//                                         (__thiscall: leave "this" out for a void *this, or name it first
//                                         to type it: void __thiscall PrepareTransform(Transform *this, byte shift))
//     d <address> <type> <name>           a global variable; type "?" leaves the type as it is
//     l <address> <name>                  a label at a place inside a function
//     i <C prototype>                     the signature of an imported function (by its name)
//     r <address>                         reset a wrong name (e.g. from Function ID): default name,
//                                         global namespace, signature left to the decompiler, no plate comment;
//                                         where no function starts, remove the global names (labels) there
//     u <address> [<parent address>]      not a function (e.g. a switch case made one by mistake):
//                                         remove it, then recompute the body of the function at parent; a JMP
//                                         to it made a call by the analysis (flow override) is a jump again
//     x <category>                        delete every data type in a category (e.g. /Demangler),
//                                         after its users were reset
//     v <function> <offset> <type> <name> a local variable of the function on its stack, e.g.
//                                         v 0040c95e -0x94 int local_94 (the offset as Ghidra counts it: local_94
//                                         is -0x94); replaces the variables it overlaps. A typed local is locked
//                                         for the decompiler: it stops joining or splitting the stack slot;
//                                         v <function> <offset> - removes a variable such a line made there
//     t <function type> <convention>      the calling convention of a function type of the types file (its C parser
//                                         knows no __thiscall), e.g. t FireFn __thiscall
//     c <call address> <C prototype>      the signature of one call through a pointer (Ghidra's "Override
//                                         Signature"), a method with its this first, e.g.
//                                         c 0044bc3f char * __thiscall getName(void *this); replaces the override
//                                         IndirectCalls.java made there (it keeps what it finds)
//   A function whose name is a target of one of the processor's call fixups (__chkstk: alloca_probe) gets it.
//   At the end every function's stack purge is set from its own RET n (or, without a RET, from the function it
//   falls into) where that differs: a convention changed by a prototype leaves the old purge behind.
//   Calling conventions the processor does not have (the hand-written math routines take EAX, EDX, EBX
//   and keep other registers) are defined in ghidra_conventions.xml next to the names file, one
//   <prototype> per convention as in Ghidra's .cspec files; each is installed into the program as a
//   specification extension (replaced when it changed) before the names are applied, so a prototype
//   in the names file can name it, e.g. int __asmcall_dx MulDiv32_reg(int a, int b, int c).
// Run with tools\re.ps1 -Script ApplyNames.java -ScriptArgs <names>,<types> -Write.
// Every entry that could not be applied is printed as "SKIP" with the reason.
// @category Flanker

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.List;

import ghidra.app.cmd.function.ApplyFunctionSignatureCmd;
import ghidra.app.util.cparser.C.CParser;
import ghidra.app.util.cparser.C.CParserUtils;
import ghidra.app.script.GhidraScript;
import ghidra.app.services.DataTypeManagerService;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.DataTypeConflictHandler;
import ghidra.program.model.data.DataTypeManager;
import ghidra.program.model.data.FunctionDefinitionDataType;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;
import ghidra.util.data.DataTypeParser;
import ghidra.util.data.DataTypeParser.AllowedDataTypes;

public class ApplyNames extends GhidraScript {
  private int applied = 0, skipped = 0;

  @Override
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DataTypeManager dtm = currentProgram.getDataTypeManager();
    if (a.length > 1) {
      String types = new String(Files.readAllBytes(Paths.get(a[1])), StandardCharsets.UTF_8);
      CParser p = new CParser(dtm, true, null);
      p.parse(types);
      println("types parsed from " + a[1]);
    }
    java.nio.file.Path conv = Paths.get(a[0]).toAbsolutePath().resolveSibling("ghidra_conventions.xml");
    if (Files.exists(conv)) conventions(new String(Files.readAllBytes(conv), StandardCharsets.UTF_8));
    List<String> lines = Files.readAllLines(Paths.get(a[0]), StandardCharsets.UTF_8);
    for (int n = 0; n < lines.size(); n++) {
      String line = lines.get(n).replace("\uFEFF", "");
      int hash = line.indexOf('#');
      if (hash >= 0) line = line.substring(0, hash);
      line = line.trim();
      if (line.isEmpty()) continue;
      try {
        apply(line, dtm);
      } catch (Exception e) {
        skip(n + 1, line, e.getClass().getSimpleName() + ": " + e.getMessage());
      }
    }
    int purges = 0;
    for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
      if (!f.isThunk() && !f.isExternal() && purgeFromRet(f)) purges++;
    }
    println(String.format("ApplyNames: %d applied, %d skipped, %d stack purges set from RET n", applied, skipped, purges));
  }

  // Installs every <prototype> of the conventions file as a specification extension of the program.
  private void conventions(String xml) throws Exception {
    java.util.regex.Matcher m =
        java.util.regex.Pattern.compile("<prototype\\s[^>]*name=\"([^\"]+)\"[\\s\\S]*?</prototype>").matcher(xml);
    ghidra.program.database.SpecExtension ext = new ghidra.program.database.SpecExtension(currentProgram);
    while (m.find()) {
      String doc = m.group(0), name = m.group(1);
      String old = ghidra.program.database.SpecExtension.getCompilerSpecExtension(currentProgram,
          ghidra.program.database.SpecExtension.Type.PROTOTYPE_MODEL, name);
      if (doc.equals(old)) continue;
      ext.addReplaceCompilerSpecExtension(doc, monitor);
      println("convention " + name + (old == null ? " installed" : " replaced"));
    }
  }

  private void skip(int lineNo, String line, String why) {
    skipped++;
    println("SKIP line " + lineNo + ": " + line + "  -- " + why);
  }

  private void apply(String line, DataTypeManager dtm) throws Exception {
    char kind = line.charAt(0);
    String rest = line.substring(1).trim();
    if (kind == 'i') {
      // a convention of ghidra_conventions.xml (ftol's __ftol) is taken out for the C parser and set after
      java.util.regex.Matcher im = java.util.regex.Pattern.compile("\\b(__asmcall\\w*|__ftol)\\b").matcher(rest);
      String iconv = im.find() ? im.group(1) : null;
      FunctionDefinitionDataType sig = parseSignature(im.replaceAll(" "));
      for (Function f : currentProgram.getFunctionManager().getExternalFunctions()) {
        if (f.getName().equals(sig.getName())) {
          signature(f, sig);
          if (iconv != null) f.setCallingConvention(iconv);
          applied++;
          return;
        }
      }
      throw new Exception("no import of this name");
    }
    if (kind == 'x') {
      ghidra.program.model.data.Category cat = dtm.getCategory(new ghidra.program.model.data.CategoryPath(rest));
      if (cat == null) {
        applied++;  // already gone
        return;
      }
      removeCategory(dtm, cat);
      applied++;
      return;
    }
    if (kind == 't') {
      String[] ta = rest.split("\\s+");
      DataType dt = byName(dtm, ta[0]);
      if (dt instanceof ghidra.program.model.data.TypeDef) dt = ((ghidra.program.model.data.TypeDef) dt).getBaseDataType();
      if (!(dt instanceof ghidra.program.model.data.FunctionDefinition)) throw new Exception("no function type of this name");
      ghidra.program.model.data.FunctionDefinition fd = (ghidra.program.model.data.FunctionDefinition) dt;
      if (!ta[1].equals(fd.getCallingConventionName())) fd.setCallingConvention(ta[1]);
      applied++;
      return;
    }
    if (kind == 'c') {
      // a call through a pointer: its signature (Ghidra's "Override Signature"), the convention named,
      // a method's this first: c 0044bc3f char * __thiscall getName(void *this)
      String[] ca = rest.split("\\s+", 2);
      Address at = toAddr(ca[0]);
      Function f = getFunctionContaining(at);
      if (f == null) throw new Exception("no function there");
      java.util.regex.Matcher m =
          java.util.regex.Pattern.compile("\\b(__cdecl|__stdcall|__thiscall)\\b").matcher(ca[1]);
      String conv = m.find() ? m.group(1) : "__cdecl";
      FunctionDefinitionDataType sig = parseSignature(m.replaceAll(" "));
      sig.setCallingConvention(conv);
      ghidra.program.model.symbol.Namespace ovns = currentProgram.getSymbolTable().getNamespace("override", f);
      if (ovns != null) {
        for (ghidra.program.model.symbol.Symbol old : currentProgram.getSymbolTable().getSymbols(ovns)) {
          if (old.getAddress().equals(at)) old.delete();
        }
      }
      ghidra.program.model.pcode.HighFunctionDBUtil.writeOverride(f, at, sig);
      applied++;
      return;
    }
    if (kind == 'u') {
      String[] ua = rest.split("\\s+");
      Address at = toAddr(ua[0]);
      // a JMP to it that the shared-return analysis made a call (CALL_RETURN) becomes a jump again
      for (ghidra.program.model.symbol.Reference ref : getReferencesTo(at)) {
        ghidra.program.model.listing.Instruction ins = getInstructionAt(ref.getFromAddress());
        if (ins != null && ins.getFlowOverride() != ghidra.program.model.listing.FlowOverride.NONE) {
          ins.setFlowOverride(ghidra.program.model.listing.FlowOverride.NONE);
        }
      }
      Function f = getFunctionAt(at);
      if (f != null) removeFunction(f);
      if (ua.length > 1) {
        Function parent = getFunctionContaining(toAddr(ua[1]));
        if (parent == null) throw new Exception("no function at the parent address");
        ghidra.app.cmd.function.CreateFunctionCmd.fixupFunctionBody(currentProgram, parent, monitor);
      }
      applied++;
      return;
    }
    if (kind == 'r') {
      Address at = toAddr(rest);
      Function f = getFunctionAt(at);
      if (f == null) {
        // no function: a wrong global name (e.g. one that became a field of a larger variable): drop its labels
        // (nothing left there is fine: the file is applied again and again)
        for (ghidra.program.model.symbol.Symbol s : currentProgram.getSymbolTable().getSymbols(at)) {
          if (s.getSource() != SourceType.DEFAULT) s.delete();
        }
        applied++;
        return;
      }
      f.setParentNamespace(currentProgram.getGlobalNamespace());
      f.setName(null, SourceType.DEFAULT);
      f.replaceParameters(new java.util.ArrayList<ghidra.program.model.listing.Parameter>(),
          Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.DEFAULT);
      f.setReturnType(ghidra.program.model.data.DataType.DEFAULT, SourceType.DEFAULT);
      f.setSignatureSource(SourceType.DEFAULT);
      setPlateComment(at, null);
      applied++;
      return;
    }
    String[] parts = rest.split("\\s+", 2);
    Address addr = toAddr(parts[0]);
    String what = parts[1].trim();
    if (kind == 'f') {
      Function f = getFunctionAt(addr);
      if (f == null) {
        Function inside = getFunctionContaining(addr);
        if (inside != null) throw new Exception("inside " + inside.getName() + " at " + inside.getEntryPoint());
        if (getInstructionAt(addr) == null) disassemble(addr);
        f = createFunction(addr, null);
        if (f == null) throw new Exception("could not create a function");
      }
      if (what.contains("(")) {
        // Ghidra's C parser does not know __thiscall: take the convention out, set it after
        java.util.regex.Matcher m =
            java.util.regex.Pattern.compile("\\b(__cdecl|__stdcall|__fastcall|__thiscall|__asmcall\\w*|__ftol)\\b").matcher(what);
        String conv = m.find() ? m.group(1) : null;
        FunctionDefinitionDataType sig = parseSignature(m.replaceAll(" "));
        ghidra.program.model.data.ParameterDefinition[] args = sig.getArguments();
        if ("__thiscall".equals(conv) && args.length > 0 && "this".equals(args[0].getName())) {
          typedThis(f, sig, dtm);
        } else {
          signature(f, sig);
          if (conv != null) f.setCallingConvention(conv);
        }
        f.setName(sig.getName(), SourceType.USER_DEFINED);
      } else {
        f.setName(what, SourceType.USER_DEFINED);
      }
      callFixup(f);
      applied++;
    } else if (kind == 'v') {
      Function f = getFunctionAt(addr);
      if (f == null) throw new Exception("no function there");
      String[] va = what.split("\\s+", 2);
      int off = Integer.decode(va[0]);
      String tn = va[1].trim();
      if (tn.equals("-")) {  // remove the local variable at this offset (a line given to the wrong function)
        ghidra.program.model.listing.Variable old = f.getStackFrame().getVariableContaining(off);
        if (old != null && !(old instanceof ghidra.program.model.listing.Parameter)
            && old.getSource() == SourceType.USER_DEFINED) {
          f.getStackFrame().clearVariable(old.getStackOffset());
        }
        applied++;
        return;
      }
      int sp = tn.lastIndexOf(' ');
      String type = tn.substring(0, sp).trim(), name = tn.substring(sp + 1).trim();
      DataType dt;
      try {
        dt = new DataTypeParser(dtm, dtm, (DataTypeManagerService) null, AllowedDataTypes.ALL).parse(type);
      } catch (ghidra.program.model.data.InvalidDataTypeException e) {
        dt = byName(dtm, type);
        if (dt == null) throw e;
      }
      dt = dtm.resolve(dt, DataTypeConflictHandler.DEFAULT_HANDLER);
      ghidra.program.model.listing.StackFrame frame = f.getStackFrame();
      for (ghidra.program.model.listing.Variable v : frame.getStackVariables()) {
        if (v instanceof ghidra.program.model.listing.Parameter) continue;
        int o = v.getStackOffset();
        if (o < off + dt.getLength() && o + v.getLength() > off) frame.clearVariable(o);
      }
      if (frame.createVariable(name, off, dt, SourceType.USER_DEFINED) == null) throw new Exception("not created");
      applied++;
    } else if (kind == 'd') {
      int sp = what.lastIndexOf(' ');
      String type = what.substring(0, sp).trim(), name = what.substring(sp + 1).trim();
      if (!type.equals("?")) {
        DataType dt;
        try {
          dt = new DataTypeParser(dtm, dtm, (DataTypeManagerService) null, AllowedDataTypes.ALL).parse(type);
        } catch (ghidra.program.model.data.InvalidDataTypeException e) {
          dt = byName(dtm, type);  // the parser does not find function types (typedef void VoidFn(void))
          if (dt == null) throw e;
        }
        dt = dtm.resolve(dt, DataTypeConflictHandler.DEFAULT_HANDLER);
        clearListing(addr, addr.add(dt.getLength() - 1));
        createData(addr, dt);
      }
      createLabel(addr, name, true, SourceType.USER_DEFINED);
      applied++;
    } else if (kind == 'l') {
      createLabel(addr, what, true, SourceType.USER_DEFINED);
      applied++;
    } else {
      throw new Exception("unknown kind '" + kind + "'");
    }
  }

  /** Sets the call fixup whose targets name this function (e.g. __chkstk -> alloca_probe: the stack probe of a big
   *  frame moves ESP by EAX, which the decompiler must know to find the frame's variables). */
  private void callFixup(Function f) throws Exception {
    ghidra.program.model.lang.PcodeInjectLibrary lib = currentProgram.getCompilerSpec().getPcodeInjectLibrary();
    for (String fx : lib.getCallFixupNames()) {
      ghidra.program.model.lang.InjectPayload p = lib.getPayload(ghidra.program.model.lang.InjectPayload.CALLFIXUP_TYPE, fx);
      if (p instanceof ghidra.program.model.lang.InjectPayloadCallfixup
          && ((ghidra.program.model.lang.InjectPayloadCallfixup) p).getTargets().contains(f.getName())) {
        if (!fx.equals(f.getCallFixup())) {
          f.setCallFixup(fx);
          println("call fixup " + fx + " set on " + f.getName());
        }
      }
    }
  }

  /** A type by its name, with pointers ("VoidFn *") and arrays of them ("FmRegimeFn *[7]", 2026-12-14): for the
   *  function types the DataTypeParser misses. */
  private DataType byName(DataTypeManager dtm, String type) {
    String base = type.trim();
    java.util.List<Integer> dims = new java.util.ArrayList<>();
    while (base.endsWith("]")) {
      int open = base.lastIndexOf('[');
      if (open < 0) return null;
      dims.add(0, Integer.decode(base.substring(open + 1, base.length() - 1).trim()));
      base = base.substring(0, open).trim();
    }
    if (!dims.isEmpty()) {
      DataType el = byName(dtm, base);
      if (el == null) return null;
      for (int i = dims.size() - 1; i >= 0; i--) el = new ghidra.program.model.data.ArrayDataType(el, dims.get(i), el.getLength(), dtm);
      return el;
    }
    int stars = 0;
    while (base.endsWith("*")) {
      base = base.substring(0, base.length() - 1).trim();
      stars++;
    }
    java.util.List<DataType> found = new java.util.ArrayList<>();
    dtm.findDataTypes(base, found);
    if (found.isEmpty()) return null;
    DataType dt = found.get(0);
    for (int i = 0; i < stars; i++) dt = new ghidra.program.model.data.PointerDataType(dt, dtm);
    return dt;
  }

  private void removeCategory(DataTypeManager dtm, ghidra.program.model.data.Category cat) throws Exception {
    for (ghidra.program.model.data.Category sub : cat.getCategories()) removeCategory(dtm, sub);
    for (DataType dt : cat.getDataTypes()) dtm.remove(dt);
  }

  private FunctionDefinitionDataType parseSignature(String text) throws Exception {
    FunctionDefinitionDataType sig =
        CParserUtils.parseSignature((DataTypeManagerService) null, currentProgram, text, true);
    if (sig == null) throw new Exception("cannot parse the prototype");
    return sig;
  }

  // A __thiscall prototype that names "this" itself, e.g. void __thiscall PrepareTransform(Transform *this,
  // byte shift): Ghidra types its own "this" only for a class namespace (which the C export cannot print),
  // so the storage is set by hand: "this" in ECX, the rest where the __thiscall model puts them.
  private void typedThis(Function f, FunctionDefinitionDataType sig, DataTypeManager dtm) throws Exception {
    ghidra.program.model.lang.PrototypeModel model = currentProgram.getCompilerSpec().getCallingConvention("__thiscall");
    if (model == null) throw new Exception("no __thiscall model");
    ghidra.program.model.data.ParameterDefinition[] args = sig.getArguments();
    DataType[] types = new DataType[args.length];  // [0] the result, then the arguments after "this"
    types[0] = dtm.resolve(sig.getReturnType(), DataTypeConflictHandler.DEFAULT_HANDLER);
    for (int i = 1; i < args.length; i++) types[i] = dtm.resolve(args[i].getDataType(), DataTypeConflictHandler.DEFAULT_HANDLER);
    // with auto parameters: [0] the result, [1] Ghidra's own "this" (ECX), [2..] the arguments
    ghidra.program.model.listing.VariableStorage[] at = model.getStorageLocations(currentProgram, types, true);
    java.util.List<ghidra.program.model.listing.Variable> params = new java.util.ArrayList<>();
    DataType self = dtm.resolve(args[0].getDataType(), DataTypeConflictHandler.DEFAULT_HANDLER);
    params.add(new ghidra.program.model.listing.ParameterImpl("this", self, at[1], currentProgram, SourceType.USER_DEFINED));
    for (int i = 1; i < args.length; i++) {
      params.add(new ghidra.program.model.listing.ParameterImpl(args[i].getName(), types[i], at[i + 1], currentProgram,
          SourceType.USER_DEFINED));
    }
    ghidra.program.model.listing.ReturnParameterImpl ret =
        new ghidra.program.model.listing.ReturnParameterImpl(types[0], at[0], currentProgram);
    f.updateFunction("__thiscall", ret, params, Function.FunctionUpdateType.CUSTOM_STORAGE, true, SourceType.USER_DEFINED);
  }

  // The stack purge (the bytes the callee pops) as its RET n says. Applying a prototype sets the purge from its
  // convention and keeps it when the convention changes (ShowStartupPicture stayed at 8 after __stdcall ->
  // __cdecl); a function without a RET of its own that falls or jumps into another (Vec3s_length into
  // Vec3s_length_reg, Cos into Sin_reg) kept the analysis' guess (4). Callers' stack depth follows the purge
  // (the decompiler, IndirectCalls.java's stack check). Set only where all RETs agree.
  private boolean purgeFromRet(Function f) {
    java.util.Set<Long> rets = new java.util.TreeSet<>();
    rets(f, rets);
    if (rets.isEmpty()) {
      for (ghidra.program.model.listing.Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
        Address next = null;
        if (ins.getFlowType().isJump() && !ins.getFlowType().isConditional() && ins.getFlows().length == 1) next = ins.getFlows()[0];
        else if (ins.getFallThrough() != null && !f.getBody().contains(ins.getFallThrough())) next = ins.getFallThrough();
        if (next == null || f.getBody().contains(next)) continue;
        Function g = getFunctionAt(next);
        if (g != null) rets(g, rets);
      }
    }
    if (rets.size() != 1) return false;
    int r = rets.iterator().next().intValue();
    if (f.getStackPurgeSize() == r) return false;
    f.setStackPurgeSize(r);
    return true;
  }

  private void rets(Function f, java.util.Set<Long> rets) {
    for (ghidra.program.model.listing.Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
      if (!ins.getMnemonicString().equals("RET")) continue;
      rets.add(ins.getNumOperands() > 0 && ins.getScalar(0) != null ? ins.getScalar(0).getValue() : 0L);
    }
  }

  private void signature(Function f, FunctionDefinitionDataType sig) throws Exception {
    ApplyFunctionSignatureCmd cmd = new ApplyFunctionSignatureCmd(f.getEntryPoint(), sig, SourceType.USER_DEFINED);
    if (!cmd.applyTo(currentProgram)) throw new Exception("signature: " + cmd.getStatusMsg());
  }
}

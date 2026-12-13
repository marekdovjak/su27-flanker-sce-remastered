// Decompilation project, phase 1: puts what we know into the Ghidra project.
// Arguments: <names file> [<C types file>]
//   The types file (tools\ghidra_types.h) is parsed first, its types go into the program.
//   The names file (tools\ghidra_names.txt), one entry per line, '#' starts a comment:
//     f <address> <name>                  a function; created if Ghidra has none there
//     f <address> <C prototype>           the same with its signature, e.g. void __cdecl SetDriver(short mode)
//     d <address> <type> <name>           a global variable; type "?" leaves the type as it is
//     l <address> <name>                  a label at a place inside a function
//     i <C prototype>                     the signature of an imported function (by its name)
//     r <address>                         reset a wrong name (e.g. from Function ID): default name,
//                                         global namespace, signature left to the decompiler, no plate comment
//     u <address> [<parent address>]      not a function (e.g. a switch case made one by mistake):
//                                         remove it, then recompute the body of the function at parent
//     x <category>                        delete every data type in a category (e.g. /Demangler),
//                                         after its users were reset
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
    println(String.format("ApplyNames: %d applied, %d skipped", applied, skipped));
  }

  private void skip(int lineNo, String line, String why) {
    skipped++;
    println("SKIP line " + lineNo + ": " + line + "  -- " + why);
  }

  private void apply(String line, DataTypeManager dtm) throws Exception {
    char kind = line.charAt(0);
    String rest = line.substring(1).trim();
    if (kind == 'i') {
      FunctionDefinitionDataType sig = parseSignature(rest);
      for (Function f : currentProgram.getFunctionManager().getExternalFunctions()) {
        if (f.getName().equals(sig.getName())) {
          signature(f, sig);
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
    if (kind == 'u') {
      String[] ua = rest.split("\\s+");
      Address at = toAddr(ua[0]);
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
      if (f == null) throw new Exception("no function there");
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
            java.util.regex.Pattern.compile("\\b(__cdecl|__stdcall|__fastcall|__thiscall)\\b").matcher(what);
        String conv = m.find() ? m.group(1) : null;
        FunctionDefinitionDataType sig = parseSignature(m.replaceAll(" "));
        signature(f, sig);
        if (conv != null) f.setCallingConvention(conv);
        f.setName(sig.getName(), SourceType.USER_DEFINED);
      } else {
        f.setName(what, SourceType.USER_DEFINED);
      }
      applied++;
    } else if (kind == 'd') {
      int sp = what.lastIndexOf(' ');
      String type = what.substring(0, sp).trim(), name = what.substring(sp + 1).trim();
      if (!type.equals("?")) {
        DataType dt = new DataTypeParser(dtm, dtm, (DataTypeManagerService) null, AllowedDataTypes.ALL).parse(type);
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

  private void signature(Function f, FunctionDefinitionDataType sig) throws Exception {
    ApplyFunctionSignatureCmd cmd = new ApplyFunctionSignatureCmd(f.getEntryPoint(), sig, SourceType.USER_DEFINED);
    if (!cmd.applyTo(currentProgram)) throw new Exception("signature: " + cmd.getStatusMsg());
  }
}

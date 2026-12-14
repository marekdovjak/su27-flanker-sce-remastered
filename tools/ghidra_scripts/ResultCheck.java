// Decompilation project, phase 5: calls through a pointer whose result the caller reads, against the return types of
// the functions they can reach (read-only).
// Arguments: <outfile>
//   The decompiler shows `extraout_var` where a caller reads more of EAX than a direct callee's prototype returns,
//   but it cannot know what a call through a pointer reaches. The five flight-model regimes (called through
//   g_fmRegimes) returned 2 at ground impact while typed void: compiled, EAX was garbage. This script:
//     - finds the vtables: the 32-bit constants a constructor stores (MOV [reg],imm32) that point at a function's
//       address in data; a vtable runs on while its dwords are functions' addresses, up to the next vtable;
//     - for every call through a pointer (CALL [reg+n], CALL reg loaded from [reg+n] or [table+reg*4], CALL [abs])
//       follows the code after it (both ways at a branch, up to 40 instructions a path) to the first read of EAX,
//       AX, AL or AH before EAX is written: the width the caller reads (1, 2, 4; AH counts as 2; RET passes the
//       result on to the caller's own callers and counts as the width of the caller's own return type);
//     - lists every function such a call can reach (the slot n of every vtable that has one, or every entry of the
//       table) whose return type is narrower than what the caller reads, with the instruction that last writes
//       EAX before each of its RETs: a MOV EAX,imm or XOR EAX,EAX there is a result the prototype lacks.
//   The vtable slots are an over-approximation (the class of `this` is not known here): read each line.
// @category Flanker

import java.io.File;
import java.io.PrintWriter;
import java.util.*;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.VoidDataType;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.scalar.Scalar;

public class ResultCheck extends GhidraScript {
  private Register eax;
  private final TreeSet<Long> vtables = new TreeSet<>();
  private Map<Long, Long> family;

  private static long find(Map<Long, Long> p, long v) {
    while (p.get(v) != v) v = p.get(v);
    return v;
  }

  private Function fnAt(long v) {
    Address a;
    try { a = toAddr(v); } catch (Exception e) { return null; }
    if (a == null || !currentProgram.getMemory().contains(a)) return null;
    Function f = getFunctionAt(a);
    if (f != null && f.isThunk()) { Function t = f.getThunkedFunction(true); if (t != null && !t.isExternal()) return t; }
    return f;
  }

  private long dword(long a) {
    try { return currentProgram.getMemory().getInt(toAddr(a)) & 0xFFFFFFFFL; } catch (Exception e) { return -1; }
  }

  private boolean inData(long v) {
    try {
      MemoryBlock b = currentProgram.getMemory().getBlock(toAddr(v));
      return b != null && !b.isExecute();
    } catch (Exception e) { return false; }
  }

  private boolean isEaxFamily(Register r) {
    return r != null && (r.equals(eax) || eax.equals(r.getBaseRegister()));
  }

  private int width(Register r) {
    if (r.getName().equals("AH")) return 2;
    return r.getBitLength() / 8;
  }

  private int retSize(Function f) {
    DataType t = f.getReturnType();
    if (t == null || t instanceof VoidDataType) return 0;
    return t.getLength();
  }

  private final Map<Long, Set<Long>> stores = new HashMap<>();
  private final Map<Long, Set<Long>> copies = new HashMap<>();

  private boolean isImportSlot(long g) {
    for (ghidra.program.model.symbol.Reference r : currentProgram.getReferenceManager().getReferencesFrom(toAddr(g)))
      if (r.isExternalReference()) return true;
    ghidra.program.model.symbol.Symbol s = getSymbolAt(toAddr(g));
    return s != null && s.isExternal();
  }

  /** Every function address stored into the global g (MOV [g],imm, or through a register from imm or another global). */
  private Set<Long> storedInto(long g, Set<Long> seen) {
    Set<Long> out = new TreeSet<>();
    if (!seen.add(g)) return out;
    out.addAll(stores.getOrDefault(g, Collections.emptySet()));
    for (long g2 : copies.getOrDefault(g, Collections.emptySet())) out.addAll(storedInto(g2, seen));
    return out;
  }

  private void collectStores() {
    Pattern abs = Pattern.compile("^dword ptr \\[(0x[0-9a-f]+)\\]$");
    for (Instruction ins : currentProgram.getListing().getInstructions(true)) {
      if (!ins.getMnemonicString().equals("MOV") || ins.getNumOperands() != 2) continue;
      Matcher m = abs.matcher(ins.getDefaultOperandRepresentation(0));
      if (!m.find()) continue;
      long g = Long.parseLong(m.group(1).substring(2), 16);
      Scalar s = ins.getScalar(1);
      if (s != null) { if (fnAt(s.getUnsignedValue()) != null) stores.computeIfAbsent(g, k -> new TreeSet<>()).add(s.getUnsignedValue()); continue; }
      Register r = ins.getRegister(1);
      if (r == null) continue;
      Instruction p = ins.getPrevious();
      for (int k = 0; p != null && k < 4; k++, p = p.getPrevious()) {
        if (!p.getMnemonicString().equals("MOV") || p.getRegister(0) == null || !p.getRegister(0).equals(r)) continue;
        Scalar s2 = p.getScalar(1);
        if (s2 != null && fnAt(s2.getUnsignedValue()) != null) stores.computeIfAbsent(g, x -> new TreeSet<>()).add(s2.getUnsignedValue());
        Matcher m2 = abs.matcher(p.getDefaultOperandRepresentation(1));
        if (m2.find()) copies.computeIfAbsent(g, x -> new TreeSet<>()).add(Long.parseLong(m2.group(1).substring(2), 16));
        break;
      }
    }
  }

  /** The bytes of EAX a register covers: AL 1, AH 2, AX 3, EAX 15. */
  private int mask(Register r) {
    switch (r.getName()) {
      case "AL": return 1;
      case "AH": return 2;
      case "AX": return 3;
      default: return 15;
    }
  }

  /** The width of EAX the code after a call reads before writing it (0: none). */
  private int readWidth(Function caller, Instruction call) {
    int best = 0;
    Deque<Object[]> todo = new ArrayDeque<>();
    Set<String> seen = new HashSet<>();
    Address ft = call.getFallThrough();
    if (ft == null) return 0;
    todo.push(new Object[] {ft, 0, 0});
    while (!todo.isEmpty()) {
      Object[] t = todo.pop();
      Address a = (Address) t[0];
      int n = (Integer) t[1];
      int written = (Integer) t[2];
      if (n > 40 || !seen.add(a + "/" + written) || !caller.getBody().contains(a)) continue;
      Instruction ins = getInstructionAt(a);
      if (ins == null) continue;
      String m = ins.getMnemonicString();
      if (m.equals("RET")) {
        int r = Math.min(4, retSize(caller));
        int need = r == 0 ? 0 : r == 1 ? 1 : r == 2 ? 3 : 15;
        if ((need & ~written) != 0) best = Math.max(best, r);
        continue;
      }
      boolean selfClear = (m.equals("XOR") || m.equals("SUB")) && ins.getNumOperands() == 2
          && ins.getRegister(0) != null && ins.getRegister(0).equals(ins.getRegister(1)) && isEaxFamily(ins.getRegister(0));
      if (!selfClear) {
        int w = 0;
        for (Object o : ins.getInputObjects()) {
          if (!(o instanceof Register) || !isEaxFamily((Register) o)) continue;
          int need = mask((Register) o) & ~written;
          if (need == 0) continue;
          w = Math.max(w, need >= 4 ? 4 : need >= 2 ? 2 : 1);
        }
        if (w > 0) { best = Math.max(best, w); continue; }
      }
      if (ins.getFlowType().isCall()) continue;
      for (Object o : ins.getResultObjects()) if (o instanceof Register && isEaxFamily((Register) o)) written |= mask((Register) o);
      if (selfClear) written |= mask(ins.getRegister(0));
      if ((written & 15) == 15) continue;
      if (ins.getFlowType().isTerminal()) continue;
      if (ins.getFlowType().isJump()) {
        for (Address f : ins.getFlows()) todo.push(new Object[] {f, n + 1, written});
        if (ins.getFlowType().isConditional() && ins.getFallThrough() != null) todo.push(new Object[] {ins.getFallThrough(), n + 1, written});
        continue;
      }
      if (ins.getFallThrough() != null) todo.push(new Object[] {ins.getFallThrough(), n + 1, written});
    }
    return best;
  }

  /** What writes EAX last before each RET of f. */
  private String eaxAtRets(Function f) {
    List<String> out = new ArrayList<>();
    for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
      if (!ins.getMnemonicString().equals("RET")) continue;
      String w = "(start of block)";
      for (Instruction p = ins.getPrevious(); p != null && f.getBody().contains(p.getAddress()); p = p.getPrevious()) {
        if (p.getFlowType().isJump() || p.getFlowType().isTerminal()) { w = "(start of block)"; break; }
        boolean hit = p.getFlowType().isCall();
        for (Object o : p.getResultObjects()) if (o instanceof Register && isEaxFamily((Register) o)) hit = true;
        if (hit) { w = p.toString(); break; }
        if (currentProgram.getReferenceManager().getReferenceCountTo(p.getAddress()) > 0 && p != ins.getPrevious()) {
          // a label: other paths join here
        }
      }
      out.add(ins.getAddress() + ": " + w);
    }
    return String.join(" | ", out);
  }

  @Override
  public void run() throws Exception {
    String[] args = getScriptArgs();
    eax = currentProgram.getRegister("EAX");
    Listing listing = currentProgram.getListing();
    collectStores();
    // 1. the vtables
    for (Instruction ins : listing.getInstructions(true)) {
      if (!ins.getMnemonicString().equals("MOV") || ins.getNumOperands() != 2) continue;
      Scalar s = ins.getScalar(1);
      if (s == null || ins.getRegister(0) != null) continue;
      long v = s.getUnsignedValue();
      if (!inData(v)) continue;
      if (fnAt(dword(v)) != null) vtables.add(v);
    }
    Map<Long, List<Long>> vt = new TreeMap<>();
    for (long v : vtables) {
      List<Long> slots = new ArrayList<>();
      Long next = vtables.higher(v);
      for (long a = v; (next == null || a < next) && slots.size() < 200; a += 4) {
        long d = dword(a);
        if (fnAt(d) == null) break;
        slots.add(d);
      }
      vt.put(v, slots);
    }
    // families: vtables that share a function at the same slot (an inherited method); a function found at more than
    // one slot index (purecall, an empty RET) links nothing
    Map<Long, Set<Integer>> posOf = new HashMap<>();
    for (List<Long> slots : vt.values()) for (int i = 0; i < slots.size(); i++) posOf.computeIfAbsent(slots.get(i), k -> new HashSet<>()).add(i);
    Map<Long, Long> parent = new HashMap<>();
    for (long v : vt.keySet()) parent.put(v, v);
    Map<String, Long> firstWith = new HashMap<>();
    for (Map.Entry<Long, List<Long>> e : vt.entrySet()) {
      List<Long> slots = e.getValue();
      for (int i = 0; i < slots.size(); i++) {
        if (posOf.get(slots.get(i)).size() > 1) continue;
        String key = i + ":" + slots.get(i);
        Long o = firstWith.putIfAbsent(key, e.getKey());
        if (o != null) { long ra = find(parent, o), rb = find(parent, e.getKey()); if (ra != rb) parent.put(rb, ra); }
      }
    }
    family = new HashMap<>();
    for (long v : vt.keySet()) family.put(v, find(parent, v));
    Pattern slotP = Pattern.compile("\\[(E[A-Z]{2})( \\+ (0x[0-9a-f]+))?\\]");
    Pattern tableP = Pattern.compile("\\[E[A-Z]{2}\\*0x4 \\+ (0x[0-9a-f]+)\\]");
    Pattern absP = Pattern.compile("\\[(0x[0-9a-f]+)\\]");
    int calls = 0, reading = 0, flagged = 0;
    Map<Function, String> famOf = new HashMap<>();
    Map<Function, List<String>> byTarget = new TreeMap<>(Comparator.comparing(Function::getEntryPoint));
    try (PrintWriter w = new PrintWriter(new File(args[0]), "UTF-8")) {
      w.println("# vtables: " + vt.size());
      for (Map.Entry<Long, List<Long>> e : vt.entrySet()) {
        StringBuilder b = new StringBuilder();
        for (long fa : e.getValue()) { Function f = fnAt(fa); b.append(' ').append(f.getName()).append(':').append(retSize(f)); }
        w.println("# vtable " + Long.toHexString(e.getKey()) + " family " + Long.toHexString(family.get(e.getKey())) + " slots " + e.getValue().size() + b);
      }
      for (Function caller : currentProgram.getFunctionManager().getFunctions(true)) {
        for (Instruction ins : listing.getInstructions(caller.getBody(), true)) {
          if (!ins.getFlowType().isCall() || !ins.getFlowType().isComputed()) continue;
          String op = ins.getDefaultOperandRepresentation(0);
          // an import through its slot is no call through a pointer
          Matcher am = absP.matcher(op);
          if (am.matches() || (op.startsWith("dword ptr [0x") && am.find())) {
            long slot = Long.parseLong(am.group(1).substring(2), 16);
            if (currentProgram.getReferenceManager().getReferencesFrom(ins.getAddress()).length > 0
                && getSymbolAt(toAddr(slot)) != null && getSymbolAt(toAddr(slot)).isExternal()) continue;
          }
          calls++;
          int width = readWidth(caller, ins);
          if (width == 0) continue;
          reading++;
          // the targets
          Set<Function> targets = new LinkedHashSet<>();
          Map<Function, Set<String>> fam = new HashMap<>();
          String how;
          String src = op;
          if (ins.getRegister(0) != null) {
            // CALL reg: the load into reg before it
            String reg = ins.getRegister(0).getName();
            src = null;
            boolean saved = reg.equals("EBX") || reg.equals("ESI") || reg.equals("EDI") || reg.equals("EBP");
            int k = 0;
            for (Instruction p = ins.getPrevious(); p != null && caller.getBody().contains(p.getAddress()) && k < 400; p = p.getPrevious(), k++) {
              if (!saved && (p.getFlowType().isCall() || p.getFlowType().isJump())) break;
              if (p.getMnemonicString().equals("MOV") && p.getRegister(0) != null && p.getRegister(0).getName().equals(reg)) {
                src = p.getDefaultOperandRepresentation(1);
                break;
              }
            }
            if (src == null) src = reg;
          }
          Matcher tm = tableP.matcher(src), sm = slotP.matcher(src), am2 = absP.matcher(src);
          if (tm.find()) {
            long t = Long.parseLong(tm.group(1).substring(2), 16);
            how = "table " + Long.toHexString(t);
            for (long a = t; a < t + 4 * 64; a += 4) { Function f = fnAt(dword(a)); if (f == null) break; targets.add(f); }
          } else if (am2.find() && !sm.find(0)) {
            long g = Long.parseLong(am2.group(1).substring(2), 16);
            if (isImportSlot(g)) { reading--; continue; }
            how = "global " + Long.toHexString(g);
            for (long fa : storedInto(g, new HashSet<>())) { Function f = fnAt(fa); if (f != null) targets.add(f); }
          } else if (src.contains("[ESP") || src.contains("[EBP")) {
            how = "stack (" + src + ")";
          } else if (slotP.matcher(src).find()) {
            Matcher m2 = slotP.matcher(src); m2.find();
            long off = m2.group(3) == null ? 0 : Long.parseLong(m2.group(3).substring(2), 16);
            how = "slot +" + Long.toHexString(off);
            for (Map.Entry<Long, List<Long>> ve : vt.entrySet()) {
              List<Long> slots = ve.getValue();
              if (off % 4 == 0 && off / 4 < slots.size()) {
                Function f = fnAt(slots.get((int) (off / 4)));
                if (f != null) { targets.add(f); fam.computeIfAbsent(f, k -> new TreeSet<>()).add(Long.toHexString(family.get(ve.getKey()))); }
              }
            }
          } else {
            how = "unknown (" + src + ")";
          }
          String site = ins.getAddress() + " in " + caller.getName() + " reads " + width + " via " + how;
          w.println("call " + site + "  targets " + targets.size());
          if (targets.isEmpty()) { w.println("# unresolved " + site); continue; }
          for (Function f : targets) {
            if (retSize(f) >= width) continue;
            byTarget.computeIfAbsent(f, k -> new ArrayList<>()).add(site);
            if (fam.containsKey(f)) famOf.put(f, String.join(",", fam.get(f)));
          }
        }
      }
      w.println();
      for (Map.Entry<Function, List<String>> e : byTarget.entrySet()) {
        Function f = e.getKey();
        flagged++;
        w.println("# narrow " + f.getEntryPoint() + " " + f.getPrototypeString(true, false) + "   family " + famOf.getOrDefault(f, "-"));
        w.println("    EAX at RET: " + eaxAtRets(f));
        for (String s : e.getValue()) w.println("    from " + s);
      }
      w.println("# calls through pointers " + calls + ", reading the result " + reading + ", narrow targets " + flagged);
    }
    println("ResultCheck: calls " + calls + ", reading " + reading + ", narrow targets " + flagged);
  }
}

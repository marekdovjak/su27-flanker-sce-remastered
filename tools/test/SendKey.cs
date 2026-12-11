// A real key press (SendInput), for keys a window message cannot give (PrtScn): use only while the
// simulator's window is in front (GetForegroundWindow + GetWindowThreadProcessId), e.g.
//   Add-Type -TypeDefinition (Get-Content tools\test\SendKey.cs -Raw); [K]::Press(0x2C)
using System; using System.Runtime.InteropServices;
public static class K {
  [StructLayout(LayoutKind.Sequential)] struct KI { public ushort vk, scan; public uint flags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Sequential)] struct IN { public uint type; public KI k; public long pad; }
  [DllImport("user32.dll")] static extern uint SendInput(uint n, IN[] i, int size);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  public static uint Press(ushort vk) { var a = new IN[2]; a[0].type = a[1].type = 1; a[0].k.vk = a[1].k.vk = vk; a[1].k.flags = 2; return SendInput(2, a, Marshal.SizeOf(typeof(IN))); }
}

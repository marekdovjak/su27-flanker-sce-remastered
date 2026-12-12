# The same part of several pictures, enlarged and side by side, each labelled with its name,
# e.g. to compare an original and a new picture of the same moment up close:
#   tools\test\crop.ps1 -Files a.png,b.png -Rect 1200,400,300,200 -Zoom 3 -Out c:\full\path\z.png
# -Diff: only says how many pixels of the first two pictures differ, and where (no -Rect needed).
param([string[]]$Files, [int[]]$Rect = @(), [int]$Zoom = 2, [string]$Out = "", [switch]$Diff)
Add-Type -AssemblyName System.Drawing
if (-not ("CropDiff" -as [type])) {
    Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class CropDiff {
  static int[] Pixels(Bitmap b) {
    var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
    var p = new int[b.Width * b.Height];
    for (int y = 0; y < b.Height; y++) Marshal.Copy(d.Scan0 + y * d.Stride, p, y * b.Width, b.Width);
    b.UnlockBits(d);
    return p;
  }
  // count, then the box of what differs: left, top, right, bottom
  public static int[] Compare(Bitmap a, Bitmap b) {
    if (a.Width != b.Width || a.Height != b.Height) return new int[] { -1, 0, 0, 0, 0 };
    int[] p = Pixels(a), q = Pixels(b);
    int n = 0, l = a.Width, t = a.Height, r = -1, bo = -1;
    for (int i = 0; i < p.Length; i++) {
      if (p[i] == q[i]) continue;
      n++;
      int x = i % a.Width, y = i / a.Width;
      l = Math.Min(l, x); t = Math.Min(t, y); r = Math.Max(r, x); bo = Math.Max(bo, y);
    }
    return new int[] { n, l, t, r, bo };
  }
}
"@
}
if ($Diff) {
    $a = [Drawing.Bitmap]::FromFile($Files[0]); $b = [Drawing.Bitmap]::FromFile($Files[1])
    $c = [CropDiff]::Compare($a, $b)
    if ($c[0] -lt 0) { "different sizes" } else { "{0} pixels differ, within {1},{2} - {3},{4}" -f [object[]]$c }
    $a.Dispose(); $b.Dispose()
    return
}
if ($Rect.Count -ne 4 -or -not $Out) { throw "-Rect x,y,w,h and -Out are needed" }
$x, $y, $w, $h = $Rect
$o = New-Object Drawing.Bitmap ($Files.Count * ($w * $Zoom + 6)), ($h * $Zoom + 30)
$g = [Drawing.Graphics]::FromImage($o)
$g.Clear([Drawing.Color]::Black)
$g.InterpolationMode = 'NearestNeighbor'
$g.PixelOffsetMode = 'Half'
$font = New-Object Drawing.Font 'Segoe UI', 12
for ($i = 0; $i -lt $Files.Count; $i++) {
    $im = [Drawing.Bitmap]::FromFile($Files[$i])
    $left = $i * ($w * $Zoom + 6)
    $g.DrawImage($im, (New-Object Drawing.Rectangle $left, 30, ($w * $Zoom), ($h * $Zoom)), (New-Object Drawing.Rectangle $x, $y, $w, $h), 'Pixel')
    $g.DrawString([IO.Path]::GetFileNameWithoutExtension($Files[$i]), $font, [Drawing.Brushes]::Yellow, $left + 4, 4)
    $im.Dispose()
}
$o.Save($Out)

# Many pictures as one small contact sheet, each labelled with its name, e.g. to
# look through the pictures of a recorded flight for a moment worth a closer look:
#   tools\test\sheet.ps1 -Dir out\test\kv -Out c:\full\path\sheet.png [-Width 480] [-Columns 4]
param([Parameter(Mandatory = $true)][string]$Dir, [Parameter(Mandatory = $true)][string]$Out,
      [int]$Width = 480, [int]$Columns = 4, [string]$Filter = "*.png")
Add-Type -AssemblyName System.Drawing
$files = Get-ChildItem $Dir -Filter $Filter | Sort-Object LastWriteTime
if (-not $files) { throw "no pictures in $Dir" }
$first = [Drawing.Image]::FromFile($files[0].FullName)
$height = [int]($Width * $first.Height / $first.Width)
$first.Dispose()
$rows = [Math]::Ceiling($files.Count / $Columns)
$sheet = New-Object Drawing.Bitmap ($Width * $Columns), (($height + 18) * $rows)
$g = [Drawing.Graphics]::FromImage($sheet)
$g.Clear([Drawing.Color]::Black)
$g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$font = New-Object Drawing.Font "Segoe UI", 9
for ($i = 0; $i -lt $files.Count; $i++) {
    $x = ($i % $Columns) * $Width; $y = [Math]::Floor($i / $Columns) * ($height + 18)
    $img = [Drawing.Image]::FromFile($files[$i].FullName)
    $g.DrawImage($img, $x, $y + 18, $Width, $height)
    $img.Dispose()
    $g.DrawString($files[$i].BaseName, $font, [Drawing.Brushes]::Yellow, $x + 2, $y + 1)
}
$g.Dispose()
$sheet.Save($Out)
$sheet.Dispose()

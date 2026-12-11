# Pictures side by side, each labelled with its name: -Dir a folder of PNGs, -Names their names
# without .png, comma separated, -Out the PNG to write (a full path).
param([string]$Dir,[string]$Names,[int]$Cols=2,[string]$Out="z.png",[int]$W=745,[int]$H=450)
Add-Type -AssemblyName System.Drawing
$f=$Names -split ","; $rows=[math]::Ceiling($f.Count/$Cols); $o=New-Object Drawing.Bitmap ($Cols*($W+5)),($rows*($H+8)); $g=[Drawing.Graphics]::FromImage($o); $g.InterpolationMode='HighQualityBicubic'
for($i=0;$i -lt $f.Count;$i++){ $im=[Drawing.Bitmap]::FromFile("$Dir\$($f[$i]).png"); $x=($i%$Cols)*($W+5); $y=[math]::Floor($i/$Cols)*($H+8); $g.DrawImage($im,$x,$y,$W,$H); $g.DrawString($f[$i],(New-Object Drawing.Font 'Segoe UI',14),[Drawing.Brushes]::Yellow,$x+4,$y+24); $im.Dispose() }
$o.Save($Out)

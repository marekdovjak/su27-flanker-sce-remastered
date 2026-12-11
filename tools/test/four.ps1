# The four F12 modes (or any pictures) side by side, cut to the game's 4:3 picture
# (-X -Y -W -H of the window's picture) and labelled: -Files full paths, comma separated.
param([Parameter(Mandatory=$true)][string]$Files,[Parameter(Mandatory=$true)][string]$Out,[int]$X=228,[int]$Y=38,[int]$W=1481,[int]$H=1111,[double]$Scale=0.5,[int]$Cols=2,[string]$Labels="original: flat;high-res: flat;original: smooth;high-res: smooth")
Add-Type -AssemblyName System.Drawing
$names=$Labels -split ";"
$f=$Files -split ","; $cw=[int]($W*$Scale); $ch=[int]($H*$Scale); $rows=[Math]::Ceiling($f.Count/$Cols)
$o=New-Object Drawing.Bitmap ($Cols*($cw+8)-8),($rows*($ch+34)); $g=[Drawing.Graphics]::FromImage($o); $g.Clear([Drawing.Color]::White)
$g.InterpolationMode = $(if($Scale -ge 1 -and $Scale -eq [int]$Scale){'NearestNeighbor'}else{'HighQualityBicubic'}); $g.PixelOffsetMode='Half'
for($i=0;$i -lt $f.Count;$i++){ $px=($i%$Cols)*($cw+8); $py=[int][Math]::Floor($i/$Cols)*($ch+34); $im=[Drawing.Bitmap]::FromFile($f[$i]); $g.DrawImage($im,(New-Object Drawing.Rectangle $px,($py+34),$cw,$ch),$X,$Y,$W,$H,'Pixel'); $g.DrawString($names[$i % $names.Count],(New-Object Drawing.Font 'Segoe UI',12,([Drawing.FontStyle]::Bold)),[Drawing.Brushes]::Black,$px+4,$py+5); $im.Dispose() }
$o.Save($Out)

# Sets keys in game\flanker.ini (the shim writes the file at its first start), e.g. before a test:
#   tools\test\ini.ps1 -Set "Windowed=0,Renderer=high-res-smooth" [-Show]
# The keys of flanker.ini are unique, so the section is not needed. Line ends stay as they are.
param([string]$Set = "", [switch]$Show)
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$ini = Join-Path $root "game\flanker.ini"
$text = [IO.File]::ReadAllText($ini)
foreach ($kv in ($Set -split "," | Where-Object { $_ })) {
    $k, $v = $kv -split "=", 2
    $re = "(?m)^" + [regex]::Escape($k) + "=[^\r\n]*"
    if ($text -notmatch $re) { throw "no key $k in $ini" }
    $text = [regex]::Replace($text, $re, { param($m) "$k=$v" })
}
[IO.File]::WriteAllText($ini, $text)
if ($Show) { $text }

# Compile proxy\out\d3d9.dll avec les outils MSVC portables installes par Codex.
param([string]$Tools = "$env:USERPROFILE\Documents\Codex\2026-12-22\j\work\portable-build")
$ErrorActionPreference='Stop'
$vc="$Tools\VC\Tools\MSVC\14.44.35207"; $sdk="$Tools\Windows Kits\10"; $v='10.0.26100.0'
$env:PATH="$vc\bin\Hostx64\x86;$env:PATH"
$env:INCLUDE="$vc\include;$sdk\Include\$v\ucrt;$sdk\Include\$v\shared;$sdk\Include\$v\um;$sdk\Include\$v\winrt"
$env:LIB="$vc\lib\x86;$sdk\Lib\$v\ucrt\x86;$sdk\Lib\$v\um\x86"
$p="$PSScriptRoot\proxy"; New-Item -ItemType Directory -Force "$p\out" | Out-Null
Push-Location "$p\out"
try {
  $src=Get-ChildItem "$p\*.c" | ForEach-Object FullName
  $inc=(Get-ChildItem "$PSScriptRoot\deps\openxr" -Recurse -Directory -Filter include | Select-Object -First 1).FullName
  & cl.exe /nologo /O2 /MT /W3 /LD /MP "/I$inc" $src "/Fe:d3d9.dll" /link "/DEF:$p\d3d9.def" user32.lib kernel32.lib advapi32.lib dxguid.lib
  if($LASTEXITCODE){ throw "echec de la compilation ($LASTEXITCODE)" }
} finally { Pop-Location }

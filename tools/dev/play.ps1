# Joue la sequence de rechargement simulee dans le vrai jeu (Steam, sans casque), puis remet la DLL et le journal du jeu.
# Donnees de test dans -S (defaut .local\test) : profil copie, journal, images de l'oeil test.ini.N.bmp.
param([string]$S,[string]$Dll,[int]$Secs=80,$Map='moscow',[string]$Shots='',[string]$IniSrc='')
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path
if(-not $S){ $S="$repo\.local\test" }; if(-not $Dll){ $Dll="$repo\proxy\out\d3d9.dll" }
$steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath; $steam=if($steam){ $steam.Replace('/','\') } else { "${env:ProgramFiles(x86)}\Steam" }; $g="$steam\steamapps\common\Call of Duty 2"
if(Get-Process CoD2SP_s -ErrorAction SilentlyContinue){ throw 'le jeu tourne deja : je ne touche a rien' }
if(-not (Test-Path $Dll)){ throw "DLL absente : $Dll (lancer build.ps1)" }
$home2="$S\home"; $ini="$S\test.ini"; New-Item -ItemType Directory -Force "$home2\main" | Out-Null
if(-not (Test-Path "$home2\main\players")){ Copy-Item "$g\main\players" "$home2\main\players" -Recurse }
if(-not $IniSrc){ $IniSrc="$PSScriptRoot\test.ini" }; Copy-Item $IniSrc $ini -Force; Get-ChildItem "$S\test.ini.*.bmp" | Remove-Item
$saved="$S\installed"; if(Test-Path "$saved\d3d9.dll"){ throw "une DLL installee attend d'etre remise : $saved" }
New-Item -ItemType Directory -Force $saved | Out-Null
$mark="$g\__CoD2SP_s"; $hadMark=Test-Path $mark   # laisse par une partie de l'utilisateur : mis de cote, remis a la fin
if(Test-Path "$g\cod2_vr.log"){ Copy-Item "$g\cod2_vr.log" "$saved\cod2_vr.log" -Force }
Copy-Item "$g\d3d9.dll" "$saved\d3d9.dll"
try {
if($hadMark){ Move-Item $mark "$saved\__CoD2SP_s" -Force }
Copy-Item $Dll "$g\d3d9.dll" -Force
$a="-applaunch 2630 +set vr_testini $ini +set fs_homepath $home2 +set r_smp_backend 0 +set r_aasamples 1 +set r_fullscreen 0 +set r_mode 6 +set r_picmip 1 +set r_glow 0 +set logfile 2 +map $Map"
$t0=Get-Date; Start-Process "$steam\steam.exe" -ArgumentList $a
Add-Type -AssemblyName System.Drawing
Add-Type 'using System;using System.Runtime.InteropServices;public class U{[DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr h,out R r);[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();public struct R{public int l,t,r,b;}}'
[void][U]::SetProcessDPIAware()
$p=$null; $n=0; $log="$g\cod2_vr.log"; $start=$null; $want=@($Shots -split ',' | Where-Object {$_} | ForEach-Object {[double]$_}); 
while(((Get-Date)-$t0).TotalSeconds -lt $Secs){
  Start-Sleep -Milliseconds 100
  if(-not $p){ $p=Get-Process CoD2SP_s -ErrorAction SilentlyContinue | Select-Object -First 1; if($p){ "pid $($p.Id)" }; continue }
  if($p.HasExited){ "termine code $($p.ExitCode)"; break }
  if(-not $start){ if((Test-Path $log) -and (Get-Item $log).LastWriteTime -gt $t0 -and (Select-String -Path $log -Pattern 'simulate: start' -Quiet)){ $start=Get-Date } else { if(((Get-Date)-$t0).TotalSeconds -gt 55){ 'pas demarre'; break }; continue } }
  if(Select-String -Path $log -Pattern 'simulate: done' -Quiet){ 'sequence finie'; [void]$p.WaitForExit(8000); break }
  $e=((Get-Date)-$start).TotalSeconds-1.5
  if($n -lt $want.Count -and $e -ge $want[$n]){ $p.Refresh(); $r=New-Object U+R; [void][U]::GetWindowRect($p.MainWindowHandle,[ref]$r); $w=$r.r-$r.l;$h=$r.b-$r.t
    if($w -gt 50){ $b=New-Object Drawing.Bitmap $w,$h; $gr=[Drawing.Graphics]::FromImage($b); $gr.CopyFromScreen($r.l,$r.t,0,0,$b.Size); $b.Save("$S\shot$n.png"); $gr.Dispose();$b.Dispose() }; $n++ }
}
if($p -and -not $p.HasExited){ $p.Refresh(); "fenetre: $($p.MainWindowTitle)"; $p.Kill(); 'ferme' }
} finally {
  if($p -and -not $p.HasExited){ $p.Kill() }
  if($p){ [void]$p.WaitForExit(5000) }
  Start-Sleep -Milliseconds 500
  if(Test-Path "$g\cod2_vr.log"){ Copy-Item "$g\cod2_vr.log" "$S\test.log" -Force }
  if(Test-Path "$saved\cod2_vr.log"){ Copy-Item "$saved\cod2_vr.log" "$g\cod2_vr.log" -Force }
  Copy-Item "$saved\d3d9.dll" "$g\d3d9.dll" -Force; Remove-Item "$saved\d3d9.dll"
  if(Test-Path $mark){ Remove-Item $mark }   # cree par cet essai
  if($hadMark){ Move-Item "$saved\__CoD2SP_s" $mark }
}

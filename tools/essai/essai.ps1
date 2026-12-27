# Launcher de debug : SteamVR + jeu + carte d'essai "vrtest" (toutes les armes), sans menu ni ecran de demarrage.
# Profil a part dans .local\essai : les sauvegardes et les reglages de la campagne ne sont pas touches.
# Les reglages VR sont ceux de l'utilisateur (settings.ini, lu comme d'habitude). La DLL installee dans le jeu est utilisee telle quelle.
#   -Carte moscow   une autre carte
#   -Faux <s>       essai sans casque (faux casque), ferme le jeu apres <s> secondes ; images de l'oeil gauche si le reglage a EyeShots
param([string]$Carte='vrtest',[int]$Faux=0,[string]$Plus='',[string]$Touche='',[string]$Ini="$PSScriptRoot\faux.ini")
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path; $home2="$repo\.local\essai"
$steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath; $steam=if($steam){ $steam.Replace('/','\') } else { "${env:ProgramFiles(x86)}\Steam" }; $g="$steam\steamapps\common\Call of Duty 2"; $t0=Get-Date
function Say($m){ '{0,4:0} s  {1}' -f ((Get-Date)-$t0).TotalSeconds,$m }
if(Get-Process CoD2SP_s -ErrorAction SilentlyContinue){ throw 'Le jeu tourne deja : ferme-le avant de relancer un essai.' }

# la carte : refaite si un de ses fichiers a change
New-Item -ItemType Directory -Force "$home2\main" | Out-Null
if(-not (Test-Path "$home2\main\players")){ Copy-Item "$g\main\players" "$home2\main\players" -Recurse }
$bsp="$home2\main\maps\vrtest.d3dbsp"
$srcTime=(Get-ChildItem $PSScriptRoot -Include *.py,*.gsc,*.menu -Recurse | Measure-Object LastWriteTime -Maximum).Maximum
if(-not (Test-Path $bsp) -or (Get-Item $bsp).LastWriteTime -lt $srcTime){
  if(Get-Command py -ErrorAction SilentlyContinue){ & py -3 "$PSScriptRoot\carte.py" $g $home2 } else { & python "$PSScriptRoot\carte.py" $g $home2 }
  if($LASTEXITCODE){ throw 'la carte d''essai n''a pas pu etre fabriquee' }
}

$mark="$g\__CoD2SP_s"; $keep="$home2\avant"
if($Faux){   # essai automatique : le journal et la marque de l'utilisateur sont remis a la fin
  New-Item -ItemType Directory -Force $keep | Out-Null
  foreach($f in 'cod2_vr.log','__CoD2SP_s'){ if(Test-Path "$g\$f"){ Copy-Item "$g\$f" "$keep\$f" -Force } }
} elseif(-not (Get-Process vrcompositor -ErrorAction SilentlyContinue)){
  Say 'demarrage de SteamVR : mets le casque et connecte-le au PC'
  if(-not (Get-Process vrserver -ErrorAction SilentlyContinue)){ Start-Process "$steam\steamapps\common\SteamVR\bin\win64\vrstartup.exe" }
  while(-not (Get-Process vrcompositor -ErrorAction SilentlyContinue)){
    if(((Get-Date)-$t0).TotalSeconds -gt 180){ throw 'SteamVR ne voit pas le casque apres 3 minutes.' }
    Start-Sleep -Milliseconds 300
  }
  Say 'casque connecte'
}
# laissee par une partie mal fermee : le jeu demanderait sinon "mode sans echec ?" dans une fenetre bloquante
if(Test-Path $mark){ Remove-Item $mark -Force }

$a="-applaunch 2630 +set fs_homepath $home2 +set r_smp_backend 0 +set r_aasamples 1 +set r_fullscreen 0 +set r_picmip 1 +set r_glow 0 +set logfile 2 +set vr_autostart 1"
if($Faux){ $a+=" +set vr_testini $Ini +set r_mode 6 $Plus"; if($Plus){ $a+=" +set developer 1 +set developer_script 1" } }
$a+=" +map $Carte"

$launch=Get-Date; Start-Process "$steam\steam.exe" -ArgumentList $a; Say 'jeu lance'
$p=$null; $log="$g\cod2_vr.log"; $con="$home2\main\console.log"
try {
  while(-not $p){
    if(((Get-Date)-$launch).TotalSeconds -gt 90){ throw 'Steam n''a pas demarre le jeu.' }
    Start-Sleep -Milliseconds 200; $p=Get-Process CoD2SP_s -ErrorAction SilentlyContinue | Select-Object -First 1
  }
  $ready=$false; $seen=''; $next=(Get-Date).AddSeconds(8)
  while(-not $p.HasExited -and ((Get-Date)-$launch).TotalSeconds -lt $(if($Faux){30}else{120})){
    Start-Sleep -Milliseconds 200
    if($Faux -and (Get-Date) -gt $next){ $next=(Get-Date).AddSeconds(2); $w=(& "$PSScriptRoot\fenetres.ps1" $p.Id) -join "`n"; if($w -ne $seen){ $seen=$w; Say $w } }
    if((Test-Path $log) -and (Get-Item $log).LastWriteTime -gt $launch -and (Select-String -Path $log -Pattern 'autostart: ' -Quiet)){ $ready=$true; break }
  }
  if($ready){ Say 'dans la carte' } else {
    Say "pas arrive dans la carte : voir $log et $con"
    if(-not $p.HasExited){ & "$PSScriptRoot\fenetres.ps1" $p.Id }
  }
  if($Faux -and -not $p.HasExited){
    Add-Type 'using System;using System.Runtime.InteropServices;public class W{[DllImport("user32.dll")]public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);}'
    $down=[long]1 -bor ([long]$(if($Touche -eq 'F'){0x21}else{0x22}) -shl 16); $end=(Get-Date).AddSeconds($Faux)
    while((Get-Date) -lt $end -and -not $p.HasExited){
      Start-Sleep -Milliseconds 400; $p.Refresh()
      if($Touche){   # une touche du jeu (G grenade, F utiliser), envoyee a sa seule fenetre
        [void][W]::PostMessage($p.MainWindowHandle,0x100,[IntPtr][int][char]$Touche,[IntPtr]$down); Start-Sleep -Milliseconds 700
        [void][W]::PostMessage($p.MainWindowHandle,0x101,[IntPtr][int][char]$Touche,[IntPtr]($down -bor 0xC0000000L)); Start-Sleep -Milliseconds 1000
      }
    }
  }
} finally {
  if($Faux){
    if($p -and -not $p.HasExited){ $p.Kill(); [void]$p.WaitForExit(5000) }
    Start-Sleep -Milliseconds 500
    if(Test-Path $log){ Copy-Item $log "$home2\faux.log" -Force }
    if(Test-Path $mark){ Remove-Item $mark -Force }
    foreach($f in 'cod2_vr.log','__CoD2SP_s'){ if(Test-Path "$keep\$f"){ Move-Item "$keep\$f" "$g\$f" -Force } }
  }
}

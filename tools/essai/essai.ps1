# Launcher de debug : SteamVR + jeu + carte d'essai "vrtest" (toutes les armes), sans menu ni ecran de demarrage.
# Profil a part dans .local\essai : les sauvegardes et les reglages de la campagne ne sont pas touches.
# Les reglages VR sont ceux de l'utilisateur (settings.ini, lu comme d'habitude). La DLL installee dans le jeu est utilisee telle quelle.
#   -Carte moscow   une autre carte
#   -Carte char     le terrain d'essai du char (carte_char.py, char.gsc), dans un profil a lui : .local\essai-char
#   -Dll <fichier>  cette DLL remplace celle du jeu le temps de l'essai : l'originale est remise et verifiee quand le jeu se ferme.
#                   Si l'essai est coupe avant, elle est remise au suivant. Un seul a la fois : verrou .local\essai.lock
#   -Faux <s>       essai sans casque (faux casque), ferme le jeu apres <s> secondes ; images de l'oeil gauche si le reglage a EyeShots
param([string]$Carte='vrtest',[int]$Faux=0,[string]$Plus='',[string]$Touche='',[string]$Ini="$PSScriptRoot\faux.ini",[string]$Dll='')
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path; $char=$Carte -eq 'char'; $home2="$repo\.local\essai$(if($char){'-char'})"
$steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath; $steam=if($steam){ $steam.Replace('/','\') } else { "${env:ProgramFiles(x86)}\Steam" }; $g="$steam\steamapps\common\Call of Duty 2"; $t0=Get-Date
function Say($m){ '{0,4:0} s  {1}' -f ((Get-Date)-$t0).TotalSeconds,$m }
if(Get-Process CoD2SP_s -ErrorAction SilentlyContinue){ throw 'Le jeu tourne deja : ferme-le avant de relancer un essai.' }

# la DLL de l'essai. Le verrou (un dossier, pris d'un coup) garde l'originale : tant qu'il est la, elle est a remettre.
$main=if($repo -match '^(.+?)\\\.local\\'){ $Matches[1] } else { $repo }; $lock="$main\.local\essai.lock"; $who='essai.ps1 -Dll'
function Sha($f){ (Get-FileHash -Algorithm SHA256 $f).Hash }
function Restore-Dll {
  # une autre version installee entre-temps n'est pas ecrasee : seule la DLL de l'essai est remplacee
  if((Test-Path "$lock\d3d9.dll") -and (Test-Path "$lock\essai.sha") -and (Sha "$g\d3d9.dll") -eq (Get-Content "$lock\essai.sha")){
    $sha=Sha "$lock\d3d9.dll"; $end=(Get-Date).AddSeconds(15)
    while($true){   # le jeu lache sa DLL un peu apres sa fin
      try { Copy-Item "$lock\d3d9.dll" "$g\d3d9.dll" -Force; if((Sha "$g\d3d9.dll") -eq $sha){ break } } catch {}
      if((Get-Date) -gt $end){ throw "La DLL d'origine n'a pas pu etre remise. Elle est gardee dans $lock ; relance l'essai pour reessayer." }
      Start-Sleep -Milliseconds 500
    }
  }
  Remove-Item $lock -Recurse -Force
}
function Swap-Dll {
  $Dll=(Resolve-Path $Dll).Path
  if(-not (Test-Path "$g\d3d9.dll")){ throw "Le mod n'est pas installe dans $g" }
  New-Item -ItemType Directory -Force "$main\.local" | Out-Null
  $told=$false
  while($true){
    try { New-Item -ItemType Directory $lock -ErrorAction Stop | Out-Null; break } catch { if(-not (Test-Path $lock)){ throw } }
    $owner=@(Get-Content "$lock\sujet.txt" -ErrorAction SilentlyContinue)
    if($owner[0] -eq $who -and -not (Get-Process -Id $owner[1] -ErrorAction SilentlyContinue | Where-Object ProcessName -match 'powershell|pwsh')){
      Restore-Dll; Say "l'essai precedent avait ete coupe : la DLL d'origine est remise"; continue
    }
    if($Faux){ throw 'Un autre essai est en cours (.local\essai.lock).' }
    if(-not $told){ $told=$true; Say "un autre essai utilise le jeu : j'attends qu'il finisse" }
    Start-Sleep -Seconds 2
  }
  Set-Content "$lock\sujet.txt" $who,$PID
  if(Get-Process CoD2SP_s -ErrorAction SilentlyContinue){ Remove-Item $lock -Recurse -Force; throw 'Le jeu tourne deja : ferme-le avant de relancer un essai.' }
  Copy-Item "$g\d3d9.dll" "$lock\copie.dll"
  if((Sha "$lock\copie.dll") -ne (Sha "$g\d3d9.dll")){ Remove-Item $lock -Recurse -Force; throw 'copie de la DLL du jeu ratee' }
  Rename-Item "$lock\copie.dll" 'd3d9.dll'
  Set-Content "$lock\essai.sha" (Sha $Dll)
  Copy-Item $Dll "$g\d3d9.dll.essai" -Force; Move-Item "$g\d3d9.dll.essai" "$g\d3d9.dll" -Force
  Say 'DLL de l''essai en place, l''originale est gardee'
}

# la carte : refaite si un de ses fichiers a change
New-Item -ItemType Directory -Force "$home2\main" | Out-Null
if(-not (Test-Path "$home2\main\players")){ Copy-Item "$g\main\players" "$home2\main\players" -Recurse }
$bsp="$home2\main\maps\$(if($char){'libya'}else{'vrtest'}).d3dbsp"; $make="$PSScriptRoot\carte$(if($char){'_char'}).py"
$srcTime=(Get-ChildItem $PSScriptRoot -Include *.py,*.gsc,*.menu -Recurse | Measure-Object LastWriteTime -Maximum).Maximum
if(-not (Test-Path $bsp) -or (Get-Item $bsp).LastWriteTime -lt $srcTime){
  if(Get-Command py -ErrorAction SilentlyContinue){ & py -3 $make $g $home2 } else { & python $make $g $home2 }
  if($LASTEXITCODE){ throw 'la carte d''essai n''a pas pu etre fabriquee' }
}

$mark="$g\__CoD2SP_s"; $keep="$home2\avant"; $p=$null; $swapped=$false
try {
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
if($Dll){ Swap-Dll; $swapped=$true }
# laissee par une partie mal fermee : le jeu demanderait sinon "mode sans echec ?" dans une fenetre bloquante
if(Test-Path $mark){ Remove-Item $mark -Force }

$a="-applaunch 2630 +set fs_homepath $home2 +set r_smp_backend 0 +set r_aasamples 1 +set r_fullscreen 0 +set r_picmip 1 +set r_glow 0 +set logfile 2 +set vr_autostart 1"
if($Faux){ $a+=" +set vr_testini $Ini +set r_mode 6 $Plus"; if($Plus){ $a+=" +set developer 1 +set developer_script 1" } }
$a+=" +map $(if($char){'libya'}else{$Carte})"

$launch=Get-Date; Start-Process "$steam\steam.exe" -ArgumentList $a; Say 'jeu lance'
$log="$g\cod2_vr.log"; $con="$home2\main\console.log"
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
  if($Dll -and -not $Faux -and -not $p.HasExited){ Say 'joue : la DLL d''origine sera remise quand le jeu sera ferme'; $p.WaitForExit() }
} finally {
  if($Faux){
    if($p -and -not $p.HasExited){ $p.Kill(); [void]$p.WaitForExit(5000) }
    Start-Sleep -Milliseconds 500
    if(Test-Path $log){ Copy-Item $log "$home2\faux.log" -Force }
    if(Test-Path $mark){ Remove-Item $mark -Force }
    foreach($f in 'cod2_vr.log','__CoD2SP_s'){ if(Test-Path "$keep\$f"){ Move-Item "$keep\$f" "$g\$f" -Force } }
  }
}
} finally {
  if($swapped -or ((Test-Path "$lock\sujet.txt") -and $Dll -and @(Get-Content "$lock\sujet.txt")[1] -eq "$PID")){
    if($p -and -not $p.HasExited){ $p.WaitForExit() }
    Restore-Dll; Say 'DLL d''origine remise et verifiee'
  }
}

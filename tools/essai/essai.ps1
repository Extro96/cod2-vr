# Launcher de debug : SteamVR + jeu + carte d'essai "vrtest" (toutes les armes), sans menu ni ecran de demarrage.
# Profil a part dans .local\essai : les sauvegardes et les reglages de la campagne ne sont pas touches.
# Les reglages VR sont ceux de l'utilisateur (settings.ini, lu comme d'habitude). La DLL installee dans le jeu est utilisee telle quelle.
#   -Carte moscow   une autre carte
#   -Carte char     le terrain d'essai du char (carte_char.py, char.gsc), dans un profil a lui : .local\essai-char
#   -Dll <fichier>  cette DLL remplace celle du jeu le temps de l'essai : l'originale est remise et verifiee quand le jeu se ferme.
#                   Un seul essai a la fois : verrou .local\essai.lock. Si l'essai est coupe (console fermee, programme tue), un gardien
#                   cache (-Garde) remet la DLL et retire le verrou ; s'il est tue aussi, le lancement suivant le fait.
# Steam n'est jamais ouvert par ce script : il attend Steam et le casque en disant ce qui manque, touche Q pour abandonner.
#   -Banc <dossier>  banc d'essai du lanceur (banc.ps1) : faux jeu, faux Steam, verrou a part
#   -Faux <s>       essai sans casque (faux casque), ferme le jeu apres <s> secondes ; images de l'oeil gauche si le reglage a EyeShots
param([string]$Carte='vrtest',[int]$Faux=0,[string]$Plus='',[string]$Touche='',[string]$Ini="$PSScriptRoot\faux.ini",[string]$Dll='',[string]$Garde='',[string]$Banc='')
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path; $char=$Carte -eq 'char'; $home2="$repo\.local\essai$(if($char){'-char'})"
$steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath; $steam=if($steam){ $steam.Replace('/','\') } else { "${env:ProgramFiles(x86)}\Steam" }; $t0=Get-Date
$main=if($repo -match '^(.+?)\\\.local\\'){ $Matches[1] } else { $repo }; $s=''
if($Banc){ $steam="$Banc\steam"; $main=$Banc; $home2="$Banc\profil"; $s='_banc'; $Dll="$Banc\essai.dll" }
$g="$steam\steamapps\common\Call of Duty 2"; $game="CoD2SP_s$s"; $lock="$main\.local\essai.lock"; $who='essai.ps1 -Dll'
# [Console] et non le pipeline : apres Ctrl+C, ecrire dans le pipeline couperait le rangement en cours
function Say($m){ [Console]::WriteLine(('{0,4:0} s  {1}' -f ((Get-Date)-$t0).TotalSeconds,$m)) }
function Alive($n){ [bool](Get-Process $n -ErrorAction SilentlyContinue) }

# --- le verrou : un dossier, pris d'un coup avec son contenu. sujet.txt : qui, PID, heure de depart du programme, quoi.
# Il garde la DLL d'origine (d3d9.dll) et l'empreinte de celle de l'essai (essai.sha) : tant qu'il est la, l'originale est a remettre.
function Sha($f){ (Get-FileHash -Algorithm SHA256 $f).Hash }
function Ticks($p){ try { "$($p.StartTime.ToUniversalTime().Ticks)" } catch { '' } }
function Owner {
  if(-not (Test-Path $lock)){ return $null }
  $l=@(Get-Content "$lock\sujet.txt" -ErrorAction SilentlyContinue); $live=$false; $id=0
  if([int]::TryParse("$($l[1])",[ref]$id)){
    $p=Get-Process -Id $id -ErrorAction SilentlyContinue
    # le meme numero peut servir a un autre programme plus tard : son heure de depart tranche
    if($p){ $live=if($l[2]){ $k=Ticks $p; -not $k -or $k -eq $l[2] } else { $p.ProcessName -match 'powershell|pwsh' } }
  }
  $at=(Get-Item $lock -ErrorAction SilentlyContinue).CreationTime
  [pscustomobject]@{ Who="$($l[0])"; Id=$id; Key="$($l[1]):$($l[2])"; What="$($l[3])"; Live=$live; Ours=("$($l[0])" -eq $who); Since=$at }
}
function Restore-Dll {
  # une autre version installee entre-temps n'est pas ecrasee : seule la DLL de l'essai est remplacee
  $d="$g\d3d9.dll"; $tmp="$d.essai"
  if((Test-Path "$lock\d3d9.dll") -and (Test-Path "$lock\essai.sha") -and (-not (Test-Path $d) -or (Sha $d) -eq (Get-Content "$lock\essai.sha"))){
    $sha=Sha "$lock\d3d9.dll"; $end=(Get-Date).AddSeconds(15)
    while($true){   # le jeu lache sa DLL un peu apres sa fin
      try {
        Copy-Item "$lock\d3d9.dll" $tmp -Force
        if((Sha $tmp) -eq $sha){ if(Test-Path $d){ [IO.File]::Replace($tmp,$d,[NullString]::Value) } else { [IO.File]::Move($tmp,$d) } }
        if((Sha $d) -eq $sha){ break }
      } catch {}
      if((Get-Date) -gt $end){ throw "La DLL d'origine n'a pas pu etre remise. Elle est gardee dans $lock ; relance l'essai pour reessayer." }
      Start-Sleep -Milliseconds 500
    }
  }
  if(Test-Path $tmp){ Remove-Item $tmp -Force }
  Remove-Item $lock -Recurse -Force
}
# Range le verrou $key ("PID:depart"), un seul programme a la fois. Rend $true s'il n'est plus la.
function Clear-Lock($key){
  $m=New-Object Threading.Mutex $false,"Local\cod2vr-essai$s"; $own=$false
  try {
    try { $own=$m.WaitOne(30000) } catch [Threading.AbandonedMutexException] { $own=$true }
    if(-not $own){ return $false }
    $o=Owner; if(-not $o -or $o.Key -ne $key){ return $true }
    Restore-Dll; return $true
  } finally { if($own){ $m.ReleaseMutex() }; $m.Dispose() }
}

if($Garde){   # le gardien : attend la fin de l'essai $Garde, et range a sa place s'il a ete coupe
  while(($o=Owner) -and $o.Key -eq $Garde){
    if(-not $o.Live -and -not (Alive $game)){
      try { if(Clear-Lock $Garde){ break } } catch { Add-Content "$main\.local\essai-gardien.log" "$(Get-Date) $_" }
    }
    Start-Sleep -Milliseconds 500
  }
  exit 0
}

# --- ce qui manque encore pour jouer, ou rien
$script:sPos=0L; $script:sAsk=''; $script:sAskAt=$t0; $script:vrTold=$false
# Steam garde en attente un jeu dont il a affiche un message, et ne lance plus rien pour ce jeu tant qu'on n'y a pas repondu
function Steam-Asks {
  $f="$steam\logs\console_log.txt"; if(-not (Test-Path $f)){ return $false }
  try {
    $fs=New-Object IO.FileStream $f,'Open','Read','ReadWrite, Delete'
    try {
      if($fs.Length -lt $script:sPos){ $script:sPos=0L; $script:sAsk='' }
      [void]$fs.Seek($script:sPos,'Begin'); $b=New-Object byte[] ($fs.Length-$script:sPos); $n=$fs.Read($b,0,$b.Length)
    } finally { $fs.Dispose() }
    $cut=if($n){ [Array]::LastIndexOf($b,[byte]10,$n-1) } else { -1 }   # la derniere ligne peut etre a moitie ecrite
    if($cut -ge 0){
      $script:sPos+=$cut+1
      foreach($x in [regex]::Matches([Text.Encoding]::UTF8.GetString($b,0,$cut+1),'(?m)^.*?(Client version: |GameAction \[AppID 2630,).*$')){
        $a=if($x.Value -match 'waiting for user response to (\w+)'){ $Matches[1] } else { '' }
        $script:sAsk=$a; $script:sAskAt=if($x.Value -match '^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\]'){ [datetime]$Matches[1] } else { Get-Date }
      }
    }
  } catch { return $false }
  [bool]$script:sAsk -and ((Get-Date)-$script:sAskAt).TotalSeconds -gt 3   # il passe aussi par la, un instant, a chaque lancement
}
function Missing {
  if(Alive $game){ return 'Le jeu tourne deja : ferme-le.' }
  if(-not (Alive "steam$s")){ return 'Steam est ferme : ouvre-le.' }
  if(-not $Banc -and -not (Get-ItemProperty 'HKCU:\Software\Valve\Steam\ActiveProcess' -ErrorAction SilentlyContinue).ActiveUser){ return 'Steam n''est pas encore connecte a ton compte.' }
  if($script:sAsk -or (Steam-Asks)){
    [void](Steam-Asks)
    if($script:sAsk){ return 'Steam attend deja ta reponse a un message pour Call of Duty 2 (dans le casque ou sur l''ecran) et ne lancera rien avant. Annule ce message, ou quitte completement Steam puis rouvre-le.' }
  }
  if(-not $Faux -and -not (Alive "vrcompositor$s")){ return 'Le casque n''est pas pret : allume-le, connecte-le au PC et attends d''etre dans SteamVR.' }
  ''
}
$keys=-not [Console]::IsInputRedirected
function Read-Key { if($keys){ try { if([Console]::KeyAvailable){ return "$([Console]::ReadKey($true).KeyChar)".ToUpper() } } catch {} }; '' }
function Check-Quit { if((Read-Key) -eq 'Q'){ throw 'Essai abandonne.' } }
function Wait-Ready {
  $told=''; $from=Get-Date
  while($w=Missing){
    if($Faux){ throw $w }
    if($w -ne $told){ $told=$w; Say $w; Say '   J''attends, et je continue tout seul des que c''est bon. Touche Q : abandonner.' }
    if($w -like 'Le casque*' -and -not $script:vrTold){
      $script:vrTold=$true; $v="$steam\steamapps\common\SteamVR\bin\win64\vrstartup.exe"
      if(-not (Alive "vrserver$s") -and (Test-Path $v)){ Start-Process $v }
    }
    if(-not $keys -and ((Get-Date)-$from).TotalSeconds -gt 180){ throw 'Toujours pas pret apres 3 minutes : essai abandonne.' }
    Check-Quit; Start-Sleep -Milliseconds 300
  }
  if($told){ Say 'pret' }
}
function Take-Lock {
  $me=Get-Process -Id $PID; $mine="$lock.$PID"; $told=''; $from=Get-Date; $script:key="${PID}:$(Ticks $me)"
  New-Item -ItemType Directory -Force "$main\.local" | Out-Null
  if(Test-Path $mine){ Remove-Item $mine -Recurse -Force }
  New-Item -ItemType Directory $mine | Out-Null
  Set-Content "$mine\sujet.txt" $who,$PID,(Ticks $me),"carte $Carte"
  try {
    while($true){
      try { [IO.Directory]::Move($mine,$lock); break } catch { if(-not (Test-Path $lock)){ Start-Sleep -Milliseconds 200; if(((Get-Date)-$from).TotalSeconds -gt 30 -and -not (Test-Path $lock)){ throw } } }
      $o=Owner; if(-not $o){ continue }
      if($o.Ours -and -not $o.Live){
        if(Alive $game){ $w='Le jeu d''un essai coupe tourne encore : ferme-le.' }
        else { if(Clear-Lock $o.Key){ Say 'l''essai precedent avait ete coupe : la DLL d''origine est remise' }; Check-Quit; continue }
      } elseif($o.Ours){ $w="Un autre essai est deja ouvert ($(if($o.What){ "$($o.What), " })depuis $('{0:HH:mm}' -f $o.Since)) : ferme-le, ou attends sa fin." }
      else {
        $w="Le jeu est pris par un autre travail : `"$(if($o.Who){ $o.Who } else { 'sans nom' })`", depuis le $('{0:dd/MM HH:mm}' -f $o.Since)."
        if($o.Id -and -not $o.Live){ $w+=" Son programme n'existe plus : demande a Claude de verifier le jeu et de retirer $lock." }
      }
      if($Faux){ throw "$w (.local\essai.lock)" }
      if($w -ne $told){ $told=$w; Say $w; Say '   J''attends, et je continue tout seul des qu''il est libre. Touche Q : abandonner.' }
      if(-not $keys -and ((Get-Date)-$from).TotalSeconds -gt 180){ throw 'Toujours occupe apres 3 minutes : essai abandonne.' }
      Check-Quit; Start-Sleep -Milliseconds 500
    }
  } finally { if(Test-Path $mine){ Remove-Item $mine -Recurse -Force } }
  $script:held=$true
  $a="-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Garde $script:key"; if($Banc){ $a+=" -Banc `"$Banc`"" }
  Start-Process powershell -WindowStyle Hidden -ArgumentList $a
}
function Swap-Dll {
  Copy-Item "$g\d3d9.dll" "$lock\copie.dll"
  if((Sha "$lock\copie.dll") -ne (Sha "$g\d3d9.dll")){ throw 'copie de la DLL du jeu ratee' }
  Set-Content "$lock\essai.sha" (Sha $Dll)
  Rename-Item "$lock\copie.dll" 'd3d9.dll'
  Copy-Item $Dll "$g\d3d9.dll.essai" -Force; [IO.File]::Replace("$g\d3d9.dll.essai","$g\d3d9.dll",[NullString]::Value)
  Say 'DLL de l''essai en place, l''originale est gardee'
}

$mark="$g\__CoD2SP_s"; $keep="$home2\avant"; $p=$null; $script:held=$false
try {
if($Dll){ $Dll=(Resolve-Path $Dll).Path }
if(-not (Test-Path "$g\d3d9.dll")){ throw "Le mod n'est pas installe dans $g" }
Wait-Ready
if($Dll -or -not $Faux){ Take-Lock; Wait-Ready }   # un essai automatique sans -Dll : celui qui le lance tient deja le verrou

if(-not $Banc){
# la carte : refaite si un de ses fichiers a change
New-Item -ItemType Directory -Force "$home2\main" | Out-Null
if(-not (Test-Path "$home2\main\players")){ Copy-Item "$g\main\players" "$home2\main\players" -Recurse }
$bsp="$home2\main\maps\$(if($char){'libya'}else{'vrtest'}).d3dbsp"; $make="$PSScriptRoot\carte$(if($char){'_char'}).py"
$srcTime=(Get-ChildItem $PSScriptRoot -Include *.py,*.gsc,*.menu -Recurse | Measure-Object LastWriteTime -Maximum).Maximum
if(-not (Test-Path $bsp) -or (Get-Item $bsp).LastWriteTime -lt $srcTime){
  if(Get-Command py -ErrorAction SilentlyContinue){ & py -3 $make $g $home2 } else { & python $make $g $home2 }
  if($LASTEXITCODE){ throw 'la carte d''essai n''a pas pu etre fabriquee' }
}
}
if($Faux){   # essai automatique : le journal et la marque de l'utilisateur sont remis a la fin
  New-Item -ItemType Directory -Force $keep | Out-Null
  foreach($f in 'cod2_vr.log','__CoD2SP_s'){ if(Test-Path "$g\$f"){ Copy-Item "$g\$f" "$keep\$f" -Force } }
}
if($Dll){ Swap-Dll }
# laissee par une partie mal fermee : le jeu demanderait sinon "mode sans echec ?" dans une fenetre bloquante
if(Test-Path $mark){ Remove-Item $mark -Force }

$a="-applaunch 2630 +set fs_homepath $home2 +set r_smp_backend 0 +set r_aasamples 1 +set r_fullscreen 0 +set r_picmip 1 +set r_glow 0 +set logfile 2 +set vr_autostart 1"
if($Faux){ $a+=" +set vr_testini $Ini +set r_mode 6 $Plus"; if($Plus){ $a+=" +set developer 1 +set developer_script 1" } }
$a+=" +map $(if($char){'libya'}else{$Carte})"

$launch=Get-Date; Start-Process "$steam\steam$s.exe" -ArgumentList $a; Say 'jeu lance'
$log="$g\cod2_vr.log"; $con="$home2\main\console.log"
try {
  $asked=$false; $limit=$launch.AddSeconds($(if($Banc){40}else{90}))
  while(-not $p){
    if(Steam-Asks){
      if(-not $asked){ $asked=$true; Say 'Steam affiche un message et attend ta reponse, dans le casque ou sur l''ecran : valide-le, le jeu partira ensuite. Touche Q : abandonner.' }
      if($keys -and -not $Faux){ $limit=(Get-Date).AddSeconds(60) }
    }
    if((Get-Date) -gt $limit){ throw "Steam n'a pas demarre le jeu. $(if($asked){ 'Il attend une reponse a un message : quitte completement Steam, rouvre-le, puis relance l''essai.' } else { 'Regarde si Steam affiche un message, puis relance l''essai.' })" }
    Check-Quit; Start-Sleep -Milliseconds 200; $p=Get-Process $game -ErrorAction SilentlyContinue | Select-Object -First 1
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
  if(-not $Faux -and -not $p.HasExited){ Say "joue$(if($Dll){ ' : la DLL d''origine sera remise quand le jeu sera ferme' })"; while(-not $p.HasExited){ Start-Sleep -Milliseconds 500 } }
} finally {
  if($Faux){
    if($p -and -not $p.HasExited){ $p.Kill(); [void]$p.WaitForExit(5000) }
    Start-Sleep -Milliseconds 500
    if(Test-Path $log){ Copy-Item $log "$home2\faux.log" -Force }
    if(Test-Path $mark){ Remove-Item $mark -Force }
    foreach($f in 'cod2_vr.log','__CoD2SP_s'){ if(Test-Path "$keep\$f"){ Move-Item "$keep\$f" "$g\$f" -Force } }
  }
}
} catch {
  if($Faux){ throw }
  Say $_.Exception.Message; $script:failed=$true
} finally {
  if($script:held){
    if($p -and -not $p.HasExited){ Say 'Le jeu tourne encore : tout sera remis en place des que tu le fermeras.' }   # par le gardien
    elseif(Clear-Lock $script:key){ Say "$(if($Dll){ 'DLL d''origine remise et verifiee' } else { 'termine' })" }
  }
}
if($script:failed){ exit 1 }

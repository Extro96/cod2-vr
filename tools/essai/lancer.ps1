# Controle du lancer de l'arme : lancee d'une main a l'autre, rattrapee, puis laissee tomber (FakeHands=13, FakeToss dans controls.c).
# Images et journal (lignes "gun: " et "throw test: ") dans .local\lancer. La DLL du jeu est remise a la fin.
#   -Gaucher   la main gauche commence
#   -Essai tenir   les mains vides et l'arme tenue par le grip (FakeHands=14, FakeHold ; lignes "hold test")
#   -Essai jumelles, -Essai grenades-main   les jumelles ou une grenade lachees, rattrapees, tombees (FakeHands=15, 16 ; lignes "item")
#   -Essai patates   les patates du tutoriel prises a la ceinture pres d'une caisse, lancees sans goupille (FakeHands=3)
param([switch]$Gaucher,[int]$Secs=45,[string]$Essai='lancer')
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path; $o="$repo\.local\$Essai\$(if($Gaucher){'gauche'}else{'droite'})"
$steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam').SteamPath.Replace('/','\'); $g="$steam\steamapps\common\Call of Duty 2"
if(Get-Process CoD2SP_s -ErrorAction SilentlyContinue){ throw 'le jeu tourne deja : je ne touche a rien' }
if(-not (Test-Path "$repo\proxy\out\d3d9.dll")){ throw 'DLL absente : lancer build.ps1' }
New-Item -ItemType Directory -Force $o | Out-Null; Get-ChildItem "$o\*.bmp" | Remove-Item
$ini="$o\$Essai.ini"; $t=Get-Content "$PSScriptRoot\$Essai.ini"; if($Gaucher){ $t=$t -replace '^RightHanded=1','RightHanded=0' }; Set-Content $ini $t -Encoding ascii
$keep="$o\d3d9.du-jeu.dll"; Copy-Item "$g\d3d9.dll" $keep -Force; $h=(Get-FileHash $keep).Hash
try { Copy-Item "$repo\proxy\out\d3d9.dll" "$g\d3d9.dll" -Force
  & "$PSScriptRoot\essai.ps1" -Faux $Secs -Ini $ini -Plus $(if($Essai -eq 'patates'){ '+set vr_nade potato' } else { '' }) }
finally { Start-Sleep 1; Copy-Item $keep "$g\d3d9.dll" -Force; "DLL du jeu remise : $((Get-FileHash "$g\d3d9.dll").Hash -eq $h)" }
Copy-Item "$repo\.local\essai\faux.log" "$o\$Essai.log" -Force
Select-String "$o\$Essai.log" -Pattern 'gun: |throw test: |hold test|item|grenade: |use: |holster: |binoculars: |fault' | ForEach-Object { $_.Line }
"$((Get-ChildItem "$o\*.bmp").Count) images dans $o"

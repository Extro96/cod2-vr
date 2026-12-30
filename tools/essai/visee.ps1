# Controle de la visee : toutes les armes a la suite, dans une seule partie, avec le faux casque. La mire est mise devant l'oeil
# gauche, l'arme tenue d'une main puis des deux. Images et journal (lignes "aim: ") dans .local\visee. La DLL du jeu est remise a la fin.
#   -Gaucher   l'arme en main gauche (dessinee en miroir)
param([switch]$Gaucher,[int]$Secs=130)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path; $o="$repo\.local\visee\$(if($Gaucher){'gauche'}else{'droite'})"
$steam=(Get-ItemProperty 'HKCU:\Software\Valve\Steam').SteamPath.Replace('/','\'); $g="$steam\steamapps\common\Call of Duty 2"
if(Get-Process CoD2SP_s -ErrorAction SilentlyContinue){ throw 'le jeu tourne deja : je ne touche a rien' }
if(-not (Test-Path "$repo\proxy\out\d3d9.dll")){ throw 'DLL absente : lancer build.ps1' }
New-Item -ItemType Directory -Force $o | Out-Null; Get-ChildItem "$o\*.bmp" | Remove-Item
$ini="$o\visee.ini"; $t=Get-Content "$PSScriptRoot\visee.ini"; if($Gaucher){ $t=$t -replace '^RightHanded=1','RightHanded=0' }; Set-Content $ini $t -Encoding ascii
$keep="$o\d3d9.du-jeu.dll"; Copy-Item "$g\d3d9.dll" $keep -Force; $h=(Get-FileHash $keep).Hash
try { Copy-Item "$repo\proxy\out\d3d9.dll" "$g\d3d9.dll" -Force
  & "$PSScriptRoot\essai.ps1" -Faux $Secs -Ini $ini -Plus '+set vr_nade aim' }
finally { Start-Sleep 1; Copy-Item $keep "$g\d3d9.dll" -Force; "DLL du jeu remise : $((Get-FileHash "$g\d3d9.dll").Hash -eq $h)" }
Copy-Item "$repo\.local\essai\faux.log" "$o\visee.log" -Force
"$((Select-String "$o\visee.log" -Pattern ' aim: .* hands ').Count) mesures, $((Get-ChildItem "$o\*.bmp").Count) images dans $o"

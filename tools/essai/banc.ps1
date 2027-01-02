# Banc d'essai du lanceur (essai.ps1, "Essai char VR.exe") : faux jeu, faux Steam, faux casque et verrou a part, dans .local\banc.
# Ni le jeu, ni Steam, ni le casque, ni le vrai verrou ne sont touches. Chaque ligne dit "ok" ou "RATE".
# Il ouvre des fenetres de console pendant plusieurs minutes, qui prennent le focus : jamais pendant que quelqu'un se sert du PC.
# Il refuse de partir si le jeu, le casque ou un essai est ouvert, et sans -LePcEstLibre.
#   -Exe <fichier>   le programme a essayer (tools\essai\out par defaut)
param([string]$Exe="$PSScriptRoot\out\Essai char VR.exe",[string]$Seul='',[switch]$LePcEstLibre)
$ErrorActionPreference='Stop'
if(-not $LePcEstLibre){ throw 'Ce banc ouvre des fenetres a l''ecran : demande d''abord si le PC est libre, puis ajoute -LePcEstLibre.' }
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path; $b="$repo\.local\banc"; $g="$b\steam\steamapps\common\Call of Duty 2"; $lock="$b\.local\essai.lock"; $bad=0
$vrai=if($repo -match '^(.+?)\\\.local\\'){ $Matches[1] } else { $repo }
if((Get-Process CoD2SP_s,vrcompositor,'Essai char VR' -ErrorAction SilentlyContinue) -or (Test-Path "$vrai\.local\essai.lock")){ throw 'Le jeu, le casque ou un essai est ouvert : rien n''est lance.' }
Get-Process '*_banc' -ErrorAction SilentlyContinue | Stop-Process -Force
if(Test-Path $b){ Remove-Item $b -Recurse -Force }
New-Item -ItemType Directory -Force $g,"$b\steam\logs","$b\.local","$b\profil\main" | Out-Null
# le faux jeu tient sa DLL ouverte comme le vrai, et se ferme quand "stop" apparait ; le faux Steam le lance, ou affiche un message, ou rien
Add-Type -OutputType ConsoleApplication -OutputAssembly "$g\CoD2SP_s_banc.exe" -TypeDefinition @'
using System;using System.IO;using System.Threading;class J{static void Main(){string d=AppDomain.CurrentDomain.BaseDirectory;
 using(new FileStream(d+"d3d9.dll",FileMode.Open,FileAccess.Read,FileShare.Read)){File.WriteAllText(d+"cod2_vr.log","autostart: banc");while(!File.Exists(d+"stop"))Thread.Sleep(100);}}}
'@
Add-Type -OutputType ConsoleApplication -OutputAssembly "$b\steam\steam_banc.exe" -TypeDefinition @'
using System;using System.IO;using System.Threading;using System.Diagnostics;class S{static void Main(string[] a){string d=AppDomain.CurrentDomain.BaseDirectory;
 if(a.Length==0){Thread.Sleep(-1);return;} string m=File.Exists(d+"mode")?File.ReadAllText(d+"mode").Trim():"";string t="["+DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss")+"] ";
 if(m=="message")File.AppendAllText(d+"logs\\console_log.txt",t+"GameAction [AppID 2630, ActionID 1] : LaunchApp waiting for user response to ShowInterstitials \"\"\n");
 if(m=="")Process.Start(new ProcessStartInfo(d+"steamapps\\common\\Call of Duty 2\\CoD2SP_s_banc.exe"){UseShellExecute=false,CreateNoWindow=true});}}
'@
Copy-Item "$b\steam\steam_banc.exe" "$b\vrcompositor_banc.exe"
Add-Type @'
using System;using System.Text;using System.Threading;using System.Runtime.InteropServices;public class C{
[DllImport("kernel32.dll",SetLastError=true)]static extern bool AttachConsole(uint p);[DllImport("kernel32.dll")]static extern bool FreeConsole();[DllImport("kernel32.dll")]static extern IntPtr GetConsoleWindow();
[DllImport("user32.dll")]static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);[DllImport("kernel32.dll")]static extern bool GenerateConsoleCtrlEvent(uint e,uint g);
[DllImport("kernel32.dll")]static extern bool SetConsoleCtrlHandler(IntPtr h,bool a);
[DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern IntPtr CreateFileW(string n,uint a,uint s,IntPtr q,uint c,uint f,IntPtr t);[DllImport("kernel32.dll")]static extern bool CloseHandle(IntPtr h);
[DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool ReadConsoleOutputCharacterW(IntPtr h,[Out]char[] b,uint n,uint xy,out uint r);
[StructLayout(LayoutKind.Explicit,Size=20)]struct R{[FieldOffset(0)]public ushort t;[FieldOffset(4)]public int down;[FieldOffset(8)]public ushort rep;[FieldOffset(10)]public ushort vk;[FieldOffset(12)]public ushort sc;[FieldOffset(14)]public char ch;[FieldOffset(16)]public uint st;}
[DllImport("kernel32.dll")]static extern bool WriteConsoleInputW(IntPtr h,R[] r,uint n,out uint w);
public static bool Do(uint p,string what,out string text){text="";FreeConsole();if(!AttachConsole(p)){text="pas de console : "+Marshal.GetLastWin32Error();return false;}bool ok=true;uint n;
 if(what=="close")ok=PostMessage(GetConsoleWindow(),0x10,IntPtr.Zero,IntPtr.Zero);
 else if(what=="ctrlc"){SetConsoleCtrlHandler(IntPtr.Zero,true);ok=GenerateConsoleCtrlEvent(0,0);Thread.Sleep(300);}
 else if(what=="text"){IntPtr h=CreateFileW("CONOUT$",0xC0000000,3,IntPtr.Zero,3,0,IntPtr.Zero);var b=new char[12000];ok=ReadConsoleOutputCharacterW(h,b,12000,0,out n);text=ok?new string(b,0,(int)n):"erreur "+Marshal.GetLastWin32Error();CloseHandle(h);}
 else{IntPtr h=CreateFileW("CONIN$",0xC0000000,3,IntPtr.Zero,3,0,IntPtr.Zero);var r=new R[2];for(int i=0;i<2;i++){r[i].t=1;r[i].down=1-i;r[i].rep=1;r[i].vk=(ushort)what[0];r[i].ch=char.ToLower(what[0]);}ok=WriteConsoleInputW(h,r,2,out n);CloseHandle(h);}
 FreeConsole();if(what=="ctrlc")SetConsoleCtrlHandler(IntPtr.Zero,false);return ok;}}
'@
$prog="$repo\Essai banc.exe"; Copy-Item $Exe $prog -Force   # il cherche les outils a cote de lui
$log=@()
function Note($m){ $script:log+=$m; [IO.File]::AppendAllText("$b\resultat.txt","$m`r`n"); $m }
function Console-Do($p,$what){ $t=''; [void][C]::Do($p.Id,$what,[ref]$t); $t }
function Wait-For($s,[scriptblock]$ok){ $e=(Get-Date).AddSeconds($s); while((Get-Date) -lt $e){ if(& $ok){ return $true }; Start-Sleep -Milliseconds 200 }; [bool](& $ok) }
function Check($name,$ok){ if(-not $ok){ $script:bad++ }; Note "$(if($ok){'ok  '}else{'RATE'}) $name" }
function Is($v){ (Get-Content "$g\d3d9.dll" -ErrorAction SilentlyContinue) -eq $v }
function Game { [bool](Get-Process CoD2SP_s_banc -ErrorAction SilentlyContinue) }
function Clean { (Is 'origine') -and -not (Test-Path $lock) -and -not (Test-Path "$g\d3d9.dll.essai") }
function Script-Of($p){ Get-CimInstance Win32_Process -Filter "ParentProcessId=$($p.Id)" | Where-Object Name -eq 'powershell.exe' }
function Run { Start-Process $prog -ArgumentList '-Banc',"`"$b`"" -PassThru }
function Says($p,$m,$s=20){ if(Wait-For $s { ((Console-Do $p 'text') -replace '\s+',' ') -like "*$m*" }){ return $true }; Note "     console : $((Console-Do $p 'text') -replace '\s+',' ')" | Out-Null; $false }
function Guards { @(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.CommandLine -like '* -Garde *' -and $_.CommandLine -like "*$b*" }) }
function Reset {
  Set-Content "$g\stop" ''; Start-Sleep -Milliseconds 400
  Get-CimInstance Win32_Process | Where-Object { $_.ProcessId -ne $PID -and $_.CommandLine -like "*-Banc*$b*" } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
  Get-Process CoD2SP_s_banc -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep -Milliseconds 300
  foreach($x in $lock,"$g\stop","$g\cod2_vr.log","$g\d3d9.dll.essai","$b\steam\mode","$b\steam\logs\console_log.txt"){ if(Test-Path $x){ Remove-Item $x -Recurse -Force } }
  Set-Content "$g\d3d9.dll" 'origine'; Set-Content "$b\essai.dll" 'essai'
  if(-not (Get-Process steam_banc -ErrorAction SilentlyContinue)){ Start-Process "$b\steam\steam_banc.exe" -WindowStyle Hidden }
  if(-not (Get-Process vrcompositor_banc -ErrorAction SilentlyContinue)){ Start-Process "$b\vrcompositor_banc.exe" -WindowStyle Hidden }
}
$tests=[ordered]@{
'partie normale'={
  $p=Run; Check 'le jeu part avec la DLL de l''essai' ((Says $p 'joue') -and (Is 'essai'))
  Set-Content "$g\stop" ''; Check 'jeu ferme : DLL remise, verrou retire' (Wait-For 15 { Clean }); Check 'le programme rend la main' (Wait-For 10 { $p.HasExited }); Check 'plus de gardien' (Wait-For 5 { -not (Guards) }) }
'console fermee, jeu ouvert'={
  $p=Run; [void](Says $p 'joue'); [void](Console-Do $p 'close'); Check 'le programme est ferme' (Wait-For 8 { $p.HasExited }); Start-Sleep 2
  Check 'le jeu continue, la DLL attend' ((Game) -and (Test-Path $lock))
  Set-Content "$g\stop" ''; Check 'jeu ferme : DLL remise, verrou retire' (Wait-For 15 { Clean }) }
'console fermee, jeu pas encore parti'={
  Set-Content "$b\steam\mode" 'rien'; $p=Run; Check 'DLL de l''essai en place' (Wait-For 20 { Is 'essai' }); [void](Console-Do $p 'close'); Check 'DLL remise, verrou retire, bien avant l''abandon automatique' (Wait-For 15 { Clean }); Check 'le programme est ferme' (Wait-For 5 { $p.HasExited }) }
'Ctrl+C, jeu pas encore parti'={
  Set-Content "$b\steam\mode" 'rien'; $p=Run; [void](Says $p 'jeu lance'); [void](Console-Do $p 'ctrlc'); Check 'DLL remise, verrou retire' (Wait-For 15 { Clean }) }
'programme et script tues'={
  Set-Content "$b\steam\mode" 'rien'; $p=Run; [void](Wait-For 20 { Is 'essai' }); $c=Script-Of $p; Stop-Process -Id $p.Id -Force; Stop-Process -Id $c.ProcessId -Force; Check 'le gardien remet la DLL' (Wait-For 15 { Clean }) }
'tout tue, gardien compris : reprise au lancement suivant'={
  Set-Content "$b\steam\mode" 'rien'; $p=Run; [void](Wait-For 20 { Is 'essai' }); $c=Script-Of $p; $gd=Guards; foreach($i in @($gd.ProcessId)+$p.Id+$c.ProcessId){ Stop-Process -Id $i -Force }
  Start-Sleep 2; Check 'verrou orphelin, DLL de l''essai encore la' ((Is 'essai') -and (Test-Path $lock))
  Remove-Item "$b\steam\mode"; $p=Run; Check 'le lancement suivant reprend le verrou et joue' (Says $p 'joue'); Check 'la copie gardee est l''originale' ((Get-Content "$lock\d3d9.dll") -eq 'origine')
  Set-Content "$g\stop" ''; Check 'DLL d''origine remise' (Wait-For 15 { Clean }) }
'verrou orphelin dont le numero sert a un autre programme'={
  New-Item -ItemType Directory $lock | Out-Null; Set-Content "$lock\sujet.txt" 'essai.ps1 -Dll',$PID,'1','carte char'; $p=Run; Check 'repris' (Says $p 'joue') }
'verrou orphelin de l''ancienne version'={
  New-Item -ItemType Directory $lock | Out-Null; Set-Content "$lock\sujet.txt" 'essai.ps1 -Dll','999999'; Copy-Item "$g\d3d9.dll" $lock; Set-Content "$g\d3d9.dll" 'vieil essai'; Set-Content "$lock\essai.sha" (Get-FileHash "$g\d3d9.dll").Hash
  $p=Run; [void](Says $p 'joue'); Set-Content "$g\stop" ''; Check 'DLL d''origine remise' (Wait-For 15 { Clean }) }
'verrou d''un autre sujet'={
  New-Item -ItemType Directory $lock | Out-Null; Set-Content "$lock\sujet.txt" 'recul des armes'; $p=Run; Check 'dit qui tient le jeu' (Says $p 'recul des armes'); Check 'rien touche' ((Is 'origine') -and (Test-Path $lock))
  Remove-Item $lock -Recurse -Force; Check 'libere : il continue seul' (Says $p 'joue') }
'verrou d''un autre sujet, touche Q'={
  New-Item -ItemType Directory $lock | Out-Null; Set-Content "$lock\sujet.txt" 'recul des armes'; $p=Run; [void](Says $p 'recul des armes'); [void](Console-Do $p 'Q')
  Check 'abandonne et le dit' (Says $p 'abandonne'); Check 'le verrou de l''autre est intact' ((Get-Content "$lock\sujet.txt") -eq 'recul des armes') }
'Steam ferme'={
  Get-Process steam_banc | Stop-Process -Force; $p=Run; Check 'le dit' (Says $p 'Steam est ferme'); Check 'rien touche' (Clean); Check 'Steam n''est pas ouvert par le lanceur' (-not (Get-Process steam_banc -ErrorAction SilentlyContinue))
  Start-Process "$b\steam\steam_banc.exe" -WindowStyle Hidden; Check 'Steam ouvert : il continue seul' (Says $p 'joue') }
'casque pas pret'={
  Get-Process vrcompositor_banc | Stop-Process -Force; $p=Run; Check 'le dit' (Says $p 'casque n''est pas pret'); Check 'rien touche' (Clean)
  Start-Process "$b\vrcompositor_banc.exe" -WindowStyle Hidden; Check 'casque pret : il continue seul' (Says $p 'joue') }
'Steam affiche un message au lancement'={
  Set-Content "$b\steam\mode" 'message'; $p=Run; Check 'le dit' (Says $p 'Steam affiche un message' 25); [void](Console-Do $p 'Q'); Check 'touche Q : tout est remis' (Wait-For 15 { Clean })
  $p2=Run; Check 'le lancement suivant previent avant de toucher au jeu' ((Says $p2 'Steam attend deja ta reponse') -and (Clean)) }
'le jeu ne part jamais'={
  Set-Content "$b\steam\mode" 'rien'; $p=Run; Check 'le dit' (Says $p 'a pas demarre le jeu' 60); Check 'tout est remis' (Wait-For 15 { Clean }) }
'double lancement'={
  $p=Run; [void](Says $p 'joue'); $p2=Run; Check 'le second le dit' (Says $p2 'Le jeu tourne deja'); [void](Console-Do $p2 'close'); Start-Sleep 2; Check 'le premier joue toujours' ((Game) -and (Is 'essai') -and -not $p.HasExited)
  Set-Content "$g\stop" ''; Check 'DLL remise' (Wait-For 15 { Clean }) }
'double lancement avant le depart du jeu'={
  Set-Content "$b\steam\mode" 'rien'; $p=Run; [void](Wait-For 20 { Is 'essai' }); $p2=Run; Check 'le second attend et le dit' (Says $p2 'Un autre essai est deja ouvert'); [void](Console-Do $p2 'close'); Check 'a la fin, DLL remise' (Wait-For 60 { Clean }) }
}
foreach($n in $tests.Keys){ if($Seul -and $n -notlike "*$Seul*"){ continue }; Reset; Note "--- $n"; & $tests[$n] }
Reset; Get-Process '*_banc' -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep -Milliseconds 500; Remove-Item $prog -Force
Note "$bad rate(s)"
exit $bad

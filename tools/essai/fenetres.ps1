# Texte des fenetres d'un processus : montre le message d'erreur du jeu quand il s'arrete au chargement.
param([int]$Id)
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class Fen{
 delegate bool P(IntPtr h,IntPtr l);
 [DllImport("user32.dll")]static extern bool EnumWindows(P p,IntPtr l);
 [DllImport("user32.dll")]static extern bool EnumChildWindows(IntPtr h,P p,IntPtr l);
 [DllImport("user32.dll")]static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
 [DllImport("user32.dll")]static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr SendMessageTimeout(IntPtr h,uint m,IntPtr w,StringBuilder l,uint f,uint t,out IntPtr r);
 static string T(IntPtr h){var b=new StringBuilder(60000);IntPtr r;SendMessageTimeout(h,13,(IntPtr)60000,b,2,1000,out r);return b.ToString();}
 public static List<string> All(uint id){var o=new List<string>();EnumWindows((h,l)=>{uint i;GetWindowThreadProcessId(h,out i);
  if(i==id){var t=T(h);if(t!="")o.Add((IsWindowVisible(h)?"[visible] ":"[cachee] ")+t);EnumChildWindows(h,(c,m)=>{var u=T(c);if(u!="")o.Add("    "+(u.Length>1500?u.Substring(u.Length-1500):u));return true;},IntPtr.Zero);}return true;},IntPtr.Zero);return o;}
}
'@
[Fen]::All($Id)

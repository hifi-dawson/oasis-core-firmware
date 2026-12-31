<# The Mandarin readings Chinese names are ordered by (src/pinyin.c, D498): writes src/pinyin_table.inc.

Each Han character's reading by itself, as Unicode gives it (kMandarin, through the Han-Latin transform of the ICU that
Windows 10 and 11 carry, so nothing is downloaded; Unicode's licence is licenses/Unicode-3.0.txt). A character with more
than one reading has the one Unicode puts first. One number a character: the syllable's place in PINYIN_SYLLABLES times
16, and its tone, 1 to 4, 5 for none, and 5 more where the vowel is an u with two dots, which is ordered after the plain
one. 0 where there is no reading.

    pwsh tools/pinyin-gen.ps1            # write it #>
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Icu {
 [DllImport("icu.dll", CharSet=CharSet.Unicode, CallingConvention=CallingConvention.Cdecl)] static extern IntPtr utrans_openU(string id,int n,int dir,IntPtr r,int rn,IntPtr pe,ref int e);
 [DllImport("icu.dll", CharSet=CharSet.Unicode, CallingConvention=CallingConvention.Cdecl)] static extern void utrans_transUChars(IntPtr t,[In,Out] char[] b,ref int len,int cap,int start,ref int limit,ref int e);
 [DllImport("icu.dll", CallingConvention=CallingConvention.Cdecl)] static extern void u_getVersion(byte[] v);
 [DllImport("icu.dll", CallingConvention=CallingConvention.Cdecl)] static extern void u_getUnicodeVersion(byte[] v);
 static IntPtr t;
 public static string Versions() { var a=new byte[4]; var b=new byte[4]; u_getVersion(a); u_getUnicodeVersion(b); return "ICU "+a[0]+"."+a[1]+", Unicode "+b[0]+"."+b[1]; }
 public static string Read(int c) {
  int e=0; if (t==IntPtr.Zero) { t=utrans_openU("Han-Latin",9,0,IntPtr.Zero,0,IntPtr.Zero,ref e); if (e>0) throw new Exception("no Han-Latin: "+e); }
  var b=new char[64]; b[0]=(char)c; int len=1, limit=1; utrans_transUChars(t,b,ref len,64,0,ref limit,ref e);
  if (e>0) throw new Exception("U+"+c.ToString("X4")+": "+e);
  return new string(b,0,len).Trim(); }
}
'@
$ranges = @(@(0x3007, 0x3007), @(0x3400, 0x4DBF), @(0x4E00, 0x9FFF), @(0xF900, 0xFAFF))
$tones = @{ 0x0304 = 1; 0x0301 = 2; 0x030C = 3; 0x0300 = 4 }
$read = @{}; $odd = 0
foreach ($r in $ranges) { foreach ($c in $r[0]..$r[1]) {
    $s = [Icu]::Read($c)
    if ($s.Length -eq 1 -and [int]$s[0] -eq $c) { continue }
    $letters = ''; $tone = 5; $dots = 0
    foreach ($x in $s.Normalize('FormD').ToCharArray()) {
        $n = [int]$x
        if ($tones.ContainsKey($n)) { $tone = $tones[$n] } elseif ($n -eq 0x308) { $dots = 5 } elseif ($n -ne 0x302) { $letters += $x }
    }
    if ($letters -cnotmatch '^[a-z]{1,6}$') { $odd++; continue }
    $read[$c] = @($letters, ($tone + $dots))
} }
$syllables = [string[]]@($read.Values | ForEach-Object { $_[0] } | Sort-Object -Unique)
[Array]::Sort($syllables, [StringComparer]::Ordinal)
$place = @{}; for ($i = 0; $i -lt $syllables.Count; $i++) { $place[$syllables[$i]] = $i }
$out = [Text.StringBuilder]::new()
[void]$out.Append("/* Made by tools/pinyin-gen.ps1 ($([Icu]::Versions())): do not edit. */`n")
function Rows($items, $each) { for ($i = 0; $i -lt $items.Count; $i += $each) { [void]$out.Append('    ' + (($items[$i..([Math]::Min($i + $each, $items.Count) - 1)]) -join ', ') + ",`n") } }
[void]$out.Append("static const char PINYIN_SYLLABLES[][7] = {`n"); Rows @($syllables | ForEach-Object { "`"$_`"" }) 14; [void]$out.Append("};`n")
$names = @()
foreach ($r in $ranges) {
    $name = 'PINYIN_{0:X4}' -f $r[0]; $names += "{0x$('{0:X4}' -f $r[0]), 0x$('{0:X4}' -f $r[1]), $name}"
    [void]$out.Append("static const uint16_t $name[] = {`n")
    Rows @($r[0]..$r[1] | ForEach-Object { if ($read.ContainsKey($_)) { $place[$read[$_][0]] * 16 + $read[$_][1] } else { 0 } }) 24
    [void]$out.Append("};`n")
}
[void]$out.Append("static const struct {`n    uint16_t from, to;`n    const uint16_t *at;`n} PINYIN_RANGES[] = {`n"); Rows $names 2; [void]$out.Append("};`n")
[IO.File]::WriteAllText((Join-Path $PSScriptRoot '../src/pinyin_table.inc'), $out.ToString())
"$($read.Count) characters, $($syllables.Count) syllables, $odd readings left out"

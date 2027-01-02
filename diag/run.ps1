param([string]$exe, [string]$label)
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public static class W {
  public delegate bool P(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(P p, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool IsHungAppWindow(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [StructLayout(LayoutKind.Sequential)] public struct R { public int l,t,r,b; }
}
"@
Write-Host "===== $label"
$p = Start-Process $exe -PassThru
Start-Sleep 20
if ($p.HasExited) { Write-Host "SALIO con codigo $($p.ExitCode)" }
else {
  $p.Refresh(); Write-Host "responde=$($p.Responding) cpu=$($p.CPU) hilos=$($p.Threads.Count)"
  [W]::EnumWindows({ param($h,$l) $id=0; [void][W]::GetWindowThreadProcessId($h,[ref]$id)
    if ($id -eq $p.Id -and [W]::IsWindowVisible($h)) { $r = New-Object W+R; [void][W]::GetWindowRect($h,[ref]$r)
      $c = New-Object Text.StringBuilder 200; [void][W]::GetClassName($h,$c,200); $t = New-Object Text.StringBuilder 200; [void][W]::GetWindowText($h,$t,200)
      Write-Host "ventana '$t' $c pos=$($r.l),$($r.t) tam=$($r.r-$r.l)x$($r.b-$r.t) colgada=$([W]::IsHungAppWindow($h))" }
    return $true }, [IntPtr]::Zero) | Out-Null
  $cdb = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64\cdb.exe"
  if (Test-Path $cdb) { & $cdb -pv -p $p.Id -y (Split-Path $exe) -c "~*kn 40; qd" 2>&1 | Select-String -Pattern "^\s*(\.|\#)?\s*\d+\s+Id:|^[0-9a-f]{2} " | Select-Object -First 160 | ForEach-Object { $_.Line -replace '^([0-9a-f]{2}) [0-9a-f`]+ [0-9a-f`]+ ','$1 ' } }
  else { Write-Host "no hay cdb" }
  $b = [Windows.Forms.Screen]::PrimaryScreen.Bounds
  $img = New-Object Drawing.Bitmap $b.Width, $b.Height; $g = [Drawing.Graphics]::FromImage($img); $g.CopyFromScreen(0,0,0,0,$img.Size)
  $small = New-Object Drawing.Bitmap $img, ([int]($b.Width/2)), ([int]($b.Height/2))
  $small.Save("$env:GITHUB_WORKSPACE\shot.jpg", [Drawing.Imaging.ImageFormat]::Jpeg)
  Write-Host "IMG $label $([Convert]::ToBase64String([IO.File]::ReadAllBytes("$env:GITHUB_WORKSPACE\shot.jpg")))"
  Stop-Process $p -Force
}

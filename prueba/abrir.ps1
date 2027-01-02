# Instala el instalador recien creado, abre el programa y comprueba que la ventana se ve.
$ErrorActionPreference = "Stop"
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class W {
  public delegate bool P(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(P p, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [StructLayout(LayoutKind.Sequential)] public struct R { public int l,t,r,b; }
}
"@
Start-Process "salida\SampleManager-Instalador.exe" -ArgumentList "/VERYSILENT","/SUPPRESSMSGBOXES","/NORESTART" -Wait
function Probar($caso) {
  $p = Start-Process "$env:ProgramFiles\Sample Manager\Sample Manager.exe" -PassThru
  Start-Sleep 20
  if ($p.HasExited) { throw "$caso : el programa se cerro solo (codigo $($p.ExitCode))" }
  $script:mejor = 0; $script:medida = "ninguna"
  [W]::EnumWindows({ param($h,$l) $id = 0; [void][W]::GetWindowThreadProcessId($h, [ref]$id)
    if ($id -eq $p.Id -and [W]::IsWindowVisible($h)) {
      $r = New-Object W+R; [void][W]::GetWindowRect($h, [ref]$r); $w = $r.r - $r.l; $a = $r.b - $r.t
      if ($w -ge 400 -and $a -ge 400 -and $w * $a -gt $script:mejor) { $script:mejor = $w * $a; $script:medida = "${w}x$a" } }
    return $true }, [IntPtr]::Zero) | Out-Null
  $p.Refresh()
  Write-Host "$caso : ventana $($script:medida), responde=$($p.Responding)"
  $bien = $script:mejor -gt 0 -and $p.Responding
  $p.CloseMainWindow() | Out-Null
  if (-not $p.WaitForExit(15000)) { Stop-Process $p -Force; throw "$caso : no se cerro" }
  if (-not $bien) { throw "$caso : la ventana no se ve" }
}
Probar "recien instalado"
python prueba\datos.py
Probar "con carpetas guardadas"
Probar "segunda apertura"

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
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr h);
  [StructLayout(LayoutKind.Sequential)] public struct R { public int l,t,r,b; }
}
"@
# Una pantalla como la de un equipo normal, para comprobar que maximizada la llena
try { Set-DisplayResolution -Width 1920 -Height 1080 -Force } catch { Write-Host "no se pudo cambiar la resolucion: $_" }
Add-Type -AssemblyName System.Windows.Forms
Start-Process "salida\SampleManager-Instalador.exe" -ArgumentList "/VERYSILENT","/SUPPRESSMSGBOXES","/NORESTART" -Wait
function Probar($caso) {
  $p = Start-Process "$env:ProgramFiles\Sample Manager\Sample Manager.exe" -PassThru
  Start-Sleep 20
  if ($p.HasExited) { throw "$caso : el programa se cerro solo (codigo $($p.ExitCode))" }
  $script:mejor = 0; $script:medida = "ninguna"; $script:ventana = [IntPtr]::Zero
  [W]::EnumWindows({ param($h,$l) $id = 0; [void][W]::GetWindowThreadProcessId($h, [ref]$id)
    if ($id -eq $p.Id -and [W]::IsWindowVisible($h)) {
      $r = New-Object W+R; [void][W]::GetWindowRect($h, [ref]$r); $w = $r.r - $r.l; $a = $r.b - $r.t
      if ($w -ge 400 -and $a -ge 400 -and $w * $a -gt $script:mejor) { $script:mejor = $w * $a; $script:medida = "${w}x$a"; $script:ventana = $h } }
    return $true }, [IntPtr]::Zero) | Out-Null
  $p.Refresh()
  Write-Host "$caso : ventana $($script:medida), responde=$($p.Responding)"
  $bien = $script:mejor -gt 0 -and $p.Responding
  if ($bien) {
    # Debe tener el boton de maximizar, crecer al usarlo y volver al restaurar
    if (([W]::GetWindowLong($script:ventana, -16) -band 0x10000) -eq 0) { throw "$caso : no tiene boton de maximizar" }
    Write-Host "$caso : al abrir maximizada=$([W]::IsZoomed($script:ventana))"
    if ($caso -eq "segunda apertura" -and -not [W]::IsZoomed($script:ventana)) { throw "$caso : no recordo que estaba maximizada" }
    [void][W]::ShowWindow($script:ventana, 3); Start-Sleep 4
    $r = New-Object W+R; [void][W]::GetWindowRect($script:ventana, [ref]$r); $w = $r.r - $r.l; $a = $r.b - $r.t
    $p.Refresh()
    Write-Host "$caso : maximizada ${w}x$a, maximizada=$([W]::IsZoomed($script:ventana)), responde=$($p.Responding)"
    $pantalla = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
    Write-Host "$caso : pantalla $($pantalla.Width)x$($pantalla.Height)"
    if (-not [W]::IsZoomed($script:ventana) -or $w -lt $pantalla.Width -or $a -lt $pantalla.Height -or -not $p.Responding) { throw "$caso : no se puede maximizar" }
    # La segunda vuelta se cierra maximizada: la siguiente debe abrir asi
    if ($caso -ne "con carpetas guardadas") { [void][W]::ShowWindow($script:ventana, 9); Start-Sleep 2 }
  }
  $p.CloseMainWindow() | Out-Null
  if (-not $p.WaitForExit(15000)) { Stop-Process $p -Force; throw "$caso : no se cerro" }
  if (-not $bien) { throw "$caso : la ventana no se ve" }
}
Probar "recien instalado"
python prueba\datos.py
Probar "con carpetas guardadas"
Probar "segunda apertura"

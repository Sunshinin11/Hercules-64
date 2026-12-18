# Roda a ROM no Ares sem janela (nao rouba foco) e converte as capturas do log em PNG.
# ROM precisa ter sido compilada com: make HERC_DEFS="-DHERC_SHOT_FRAMES=120,600,..."
param([int]$Segundos = 60, [string]$Rom = "", [string]$Ares = $(if ($env:ARES_PATH) { $env:ARES_PATH } else { "ares" }), [string]$Python = $(if ($env:PYTHON_PATH) { $env:PYTHON_PATH } else { "python" }))
$portDir = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$build = Join-Path $portDir "build"
if (-not $Rom) { $Rom = Join-Path $build "hercules_n64.z64" }
$log = Join-Path $build "telemetria.log"; $err = Join-Path $build "ares_stderr.tmp"
Remove-Item -Force -ErrorAction SilentlyContinue $log, $err
$p = Start-Process $Ares -ArgumentList "--system `"Nintendo 64`" `"$Rom`"" -WindowStyle Hidden -PassThru -RedirectStandardOutput $log -RedirectStandardError $err
Start-Sleep -Seconds $Segundos
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
Remove-Item -Force -ErrorAction SilentlyContinue $err
& $Python -I (Join-Path $PSScriptRoot "extract_shots.py") $log (Join-Path $build "shots")

# Ciclo de teste: compila com as opcoes pedidas, roda a ROM no Ares sem janela e
# guarda tudo em build\perf\<Nome>.* (build.log, z64, log, shots e status).
# Exemplo: powershell -ExecutionPolicy Bypass -File tools\ciclo.ps1 -Nome censo -Defs "-DHERC_AUTOSTART=1 -DHERC_FPSLOG=1 -DHERC_GUEST_CENSUS"
param(
    [string]$Nome = "ciclo",
    [string]$Defs = "-DHERC_AUTOSTART=1 -DHERC_FPSLOG=1",
    [string[]]$Vars = @(),
    [int]$Segundos = 330,
    [switch]$SemAres,
    [string]$Ares = $(if ($env:ARES_PATH) { $env:ARES_PATH } else { "ares" }),
    [string]$Python = $(if ($env:PYTHON_PATH) { $env:PYTHON_PATH } else { "python" })
)
$portDir = Split-Path -Parent $PSScriptRoot
$perf = Join-Path $portDir "build\perf"
New-Item -ItemType Directory -Force -Path $perf | Out-Null
$status = Join-Path $perf "$Nome.status"
Set-Content -Path $status -Value "inicio $(Get-Date -Format s)"

# O make roda no bash do MSYS2 (receitas usam sh, redirecionamentos e utilitarios Unix).
function To-Msys([string]$path) { $d = $path.Substring(0, 1).ToLower(); return "/$d" + $path.Substring(2).Replace('\', '/') }
$buildLog = Join-Path $perf "$Nome-build.log"
$vars = ($Vars | ForEach-Object { "'" + $_.Replace("'", "") + "'" }) -join ' '
$defs = $Defs.Replace("'", "")
$cmd = "export N64_INST=/c/msys64/pyrite64-sdk PATH=/c/msys64/pyrite64-sdk/bin:/usr/bin:`$PATH; " +
       "cd '$(To-Msys $portDir)' && { which -a make; make --version | head -1; } > '$(To-Msys $buildLog).make' 2>&1; make -f tools/ciclo.mk -j8 all 'HERC_DEFS=$defs' $vars > '$(To-Msys $buildLog)' 2>&1"
& "C:\msys64\usr\bin\bash.exe" -lc $cmd
$buildCode = $LASTEXITCODE
Add-Content -Path $status -Value "build=$buildCode $(Get-Date -Format s)"
if ($buildCode -ne 0) { Add-Content -Path $status -Value "fim"; exit $buildCode }

$rom = Join-Path $perf "$Nome.z64"
Copy-Item -Force (Join-Path $portDir "build\hercules_n64.z64") $rom
if ($SemAres) { Add-Content -Path $status -Value "fim"; exit 0 }

$log = Join-Path $perf "$Nome.log"
$err = Join-Path $perf "$Nome.err"
Get-Process ares -ErrorAction SilentlyContinue | Stop-Process -Force
$p = Start-Process $Ares -ArgumentList "--system `"Nintendo 64`" `"$rom`"" -WindowStyle Hidden -PassThru -RedirectStandardOutput $log -RedirectStandardError $err
Start-Sleep -Seconds $Segundos
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
Add-Content -Path $status -Value "ares=ok $(Get-Date -Format s)"
& $Python -I (Join-Path $PSScriptRoot "extract_shots.py") $log (Join-Path $perf "$Nome-shots") *> (Join-Path $perf "$Nome-shots.txt")
Add-Content -Path $status -Value "fim"

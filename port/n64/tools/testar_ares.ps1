# testar_ares.ps1 - Executa Ares v148 com a ROM hercules_n64.z64, captura telemetria e screenshot
param(
    [int]$Segundos = 4,
    [string]$Rom = "",
    [string]$Ares = $(if ($env:ARES_PATH) { $env:ARES_PATH } else { "ares" })
)

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$portDir = Split-Path -Parent $scriptDir
$buildDir = Join-Path $portDir "build"

if (-not (Test-Path $buildDir)) {
    New-Item -ItemType Directory -Path $buildDir -Force | Out-Null
}

if (-not $Rom) {
    $Rom = Join-Path $buildDir "hercules_n64.z64"
}

if (-not (Test-Path $Rom)) {
    Write-Error "ROM nao encontrada: $Rom"
    exit 1
}

if (-not (Test-Path $Ares) -and -not (Get-Command $Ares -ErrorAction SilentlyContinue)) {
    Write-Error "Ares nao encontrado em: $Ares"
    exit 1
}

$logPath = Join-Path $buildDir "telemetria.log"
$tempErr = Join-Path $buildDir "ares_tmp_err.log"
$shotPath = Join-Path $buildDir "screenshot.png"
$captureScript = Join-Path $scriptDir "capture_screen.py"

# Limpa logs anteriores e arquivos soltos
Remove-Item -Force -ErrorAction SilentlyContinue $logPath, $tempErr, (Join-Path $buildDir "telemetria_err.log")

Write-Host "=========================================="
Write-Host "Iniciando teste automatizado no Ares v148"
Write-Host "ROM: $Rom"
Write-Host "Tempo: $Segundos segundos"
Write-Host "=========================================="

# Fecha instancias anteriores do Ares se houver
Get-Process ares -ErrorAction SilentlyContinue | Stop-Process -Force

# Inicia Ares redirecionando stdout e stderr
$proc = Start-Process -FilePath $Ares -ArgumentList "--system `"Nintendo 64`" `"$Rom`"" -RedirectStandardOutput $logPath -RedirectStandardError $tempErr -PassThru

# Assegura foco para execucao continua no Ares
Start-Sleep -Milliseconds 600
try {
    $wshell = New-Object -ComObject WScript.Shell
    $wshell.AppActivate('hercules_n64') | Out-Null
    $wshell.AppActivate('ares') | Out-Null
} catch {}

Start-Sleep -Seconds $Segundos

# Captura screenshot da tela: exatamente um screenshot sobrescrito em build/screenshot.png
try {
    py "$captureScript" "$shotPath"
} catch {
    Write-Warning "Nao foi possivel capturar screenshot: $_"
}

# Finaliza o processo do Ares
if (-not $proc.HasExited) {
    Stop-Process -Id $proc.Id -Force
    $proc.WaitForExit(3000) | Out-Null
}
Start-Sleep -Milliseconds 300

# Mescla stderr no telemetria.log e apaga o arquivo temporario
if (Test-Path $tempErr) {
    try {
        $errContent = Get-Content $tempErr -Raw -ErrorAction SilentlyContinue
        if ($errContent -and $errContent.Trim()) {
            Add-Content -Path $logPath -Value "`n[ARES STDERR]`n$errContent"
        }
    } catch {}
    for ($i = 0; $i -lt 5; $i++) {
        try {
            Remove-Item -Force $tempErr -ErrorAction Stop
            break
        } catch {
            Start-Sleep -Milliseconds 200
        }
    }
}

Write-Host "Ares finalizado com sucesso."
Write-Host "Telemetria gravada em: $logPath"
Write-Host "=========================================="
Write-Host "Conteudo da telemetria capturada:"
Write-Host "=========================================="
if (Test-Path $logPath) {
    Get-Content $logPath
} else {
    Write-Warning "Nenhum arquivo de log gerado!"
}

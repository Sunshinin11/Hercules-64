# Fila de testes do Hercules N64. Inicie uma vez e deixe a janela aberta:
#   powershell -ExecutionPolicy Bypass -File tools\fila.ps1
# A cada pedido build\perf\fila\<nome>.json (campos Defs, Vars, Segundos, SemAres) roda
# somente tools\ciclo.ps1 com essas opcoes. Nenhum outro comando e executado.
# Se o disco sumir, a fila espera ele voltar e continua. Para parar: Ctrl+C.
$portDir = Split-Path -Parent $PSScriptRoot
$fila = Join-Path $portDir "build\perf\fila"
$ciclo = Join-Path $PSScriptRoot "ciclo.ps1"
Write-Host "Fila de testes aguardando pedidos em $fila"
$avisado = $false
while ($true) {
    try {
        if (-not (Test-Path $ciclo)) {
            if (-not $avisado) { Write-Host "$(Get-Date -Format T) pasta do projeto indisponivel, aguardando o disco"; $avisado = $true }
            Start-Sleep -Seconds 10; continue
        }
        if ($avisado) { Write-Host "$(Get-Date -Format T) disco de volta"; $avisado = $false }
        New-Item -ItemType Directory -Force -Path $fila | Out-Null
        foreach ($req in Get-ChildItem -Path $fila -Filter *.json -ErrorAction SilentlyContinue | Sort-Object Name) {
            $nome = $req.BaseName
            if ($nome -notmatch '^[A-Za-z0-9_-]+$') { Rename-Item $req.FullName "$($req.Name).invalido"; continue }
            try { $p = Get-Content $req.FullName -Raw | ConvertFrom-Json } catch { Rename-Item $req.FullName "$($req.Name).invalido"; continue }
            $running = "$($req.FullName).rodando"
            Rename-Item $req.FullName $running
            $opts = @{ Nome = $nome }
            if ($p.Defs) { $opts.Defs = [string]$p.Defs }
            if ($p.Vars) { $opts.Vars = @($p.Vars | ForEach-Object { [string]$_ }) }
            if ($p.Segundos) { $opts.Segundos = [int]$p.Segundos }
            if ($p.SemAres) { $opts.SemAres = $true }
            Write-Host "$(Get-Date -Format T) rodando $nome"
            $saida = Join-Path $fila "$nome.saida.txt"
            try { & $ciclo @opts *> $saida } catch { try { $_ | Out-File -Append $saida } catch {} }
            try { Rename-Item $running "$($req.FullName).feito" } catch {}
            Write-Host "$(Get-Date -Format T) terminou $nome"
        }
    } catch {
        Write-Host "$(Get-Date -Format T) erro na fila: $($_.Exception.Message)"
    }
    Start-Sleep -Seconds 5
}

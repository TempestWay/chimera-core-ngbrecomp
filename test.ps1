param([Parameter(Mandatory)][string]$Iso,
      [Parameter(Mandatory)][string]$Core)
$ErrorActionPreference='Stop'
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Iso=(Resolve-Path -LiteralPath $Iso).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
$work=New-Item -ItemType Directory -Force -Path "$PSScriptRoot/build/test-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
Push-Location $work.FullName
try {
    1..4 | ForEach-Object {'|.|..............|'} | Set-Content -Encoding ascii movie.txt
    & $runner --new-project disc.chimeraProject $Core --file "disc=$Iso" --movie movie.txt
    if ($LASTEXITCODE) {throw 'Falha ao criar o projeto'}
    & $runner --project disc.chimeraProject $Core --files (Split-Path -LiteralPath $Iso) --gpu --cache-dir cache --frames 4 --dump RAM=boot.ram --screenshot 3=boot.tga
    if ($LASTEXITCODE) {throw 'Falha no teste de inicialização'}
    if ((Get-Item boot.ram).Length -ne 64MB) {throw 'Tamanho de RAM inesperado'}
    Get-FileHash boot.ram
} finally {
    Pop-Location
}


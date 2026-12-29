param([Parameter(Mandatory)][string]$Iso,
      [Parameter(Mandatory)][string]$Core,
      [ValidateRange(4,3600)][int]$Frames=4)
$ErrorActionPreference='Stop'
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Iso=(Resolve-Path -LiteralPath $Iso).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
$work=New-Item -ItemType Directory -Force -Path "$PSScriptRoot/build/test-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
Push-Location $work.FullName
try {
    1..$Frames | ForEach-Object {'||    0,    0,    0,    0,..............|'} | Set-Content -Encoding ascii movie.txt
    & $runner --new-project disc.chimeraProject $Core --file "disc=$Iso" --movie movie.txt
    if ($LASTEXITCODE) {throw 'Falha ao criar o projeto'}
    & $runner --project disc.chimeraProject $Core --files (Split-Path -LiteralPath $Iso) --gpu --cache-dir cache --frames $Frames --dump RAM=boot.ram --screenshot "$($Frames-1)=boot.tga" *> boot.log
    if ($LASTEXITCODE) {throw 'Falha no teste de inicialização'}
    if ((Get-Item boot.ram).Length -ne 64MB) {throw 'Tamanho de RAM inesperado'}
    Get-FileHash boot.ram
    $status=Select-String -Path boot.log -Pattern 'NGB boot:|NGB frame |NGB swap |renderer on'
    $status | Select-Object -Last 10 | ForEach-Object {$_.Line}
    if ($status.Line -match 'NGB boot:') {throw "Execução interrompida. Consulte $work\boot.log"}
    if (!($status.Line -match 'NGB frame ')) {throw 'Sem imagem recebida do Vulkan'}
} finally {
    Pop-Location
}





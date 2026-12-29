param([Parameter(Mandatory)][string]$Iso,
      [Parameter(Mandatory)][string]$Core)
$ErrorActionPreference='Stop'
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Iso=(Resolve-Path -LiteralPath $Iso).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
$work=New-Item -ItemType Directory -Force -Path "$PSScriptRoot/build/state-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
Push-Location $work.FullName
try {
    $movie="$PSScriptRoot/tests/chapter1.txt"
    # --state restarts movie input at line one in 414da0c9.
    Get-Content $movie | Select-Object -Skip 3200 | Set-Content -Encoding ascii tail.txt
    & $runner --new-project full.chimeraProject $Core --file "disc=$Iso" --movie $movie
    if($LASTEXITCODE) {throw 'Cannot create full project'}
    & $runner --new-project tail.chimeraProject $Core --file "disc=$Iso" --movie tail.txt
    if($LASTEXITCODE) {throw 'Cannot create tail project'}
    $common=@('--files',(Split-Path -LiteralPath $Iso),'--gpu','--cache-dir','cache')
    & $runner --project full.chimeraProject $Core @common --frames 3500 --save-state 3199=tas.state --dump RAM=direct.ram --screenshot 3499=direct.tga --export-savedata direct *> direct.log
    if($LASTEXITCODE -or !(Test-Path tas.state)) {throw "State creation failed in $work"}
    & $runner --project tail.chimeraProject $Core @common --state tas.state --frames 300 --dump RAM=restored.ram --screenshot 299=restored.tga --export-savedata restored *> restored.log
    if($LASTEXITCODE -or !(Select-String -Path restored.log -Pattern 'NGB rebuilt Vulkan')) {throw "State restore failed in $work"}
    foreach($name in 'direct','restored') {
        if((Select-String -Path "$name.log" -Pattern 'NGB boot:') -or !(Select-String -Path "$name.log" -Pattern 'NGB swap 3480')) {throw "Replay stopped in $work"}
    }
    foreach($suffix in '/5443000D.ngbs','.ram','.tga') {
        $hash=(Get-FileHash "direct$suffix").Hash
        if($hash -ne (Get-FileHash "restored$suffix").Hash) {throw "Mismatch $suffix in $work"}
        Write-Output "Same $suffix $hash"
    }
    Write-Output $work.FullName
} finally {
    Pop-Location
}

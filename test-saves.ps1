param([Parameter(Mandatory)][string]$Iso,
      [Parameter(Mandatory)][string]$Core)
$ErrorActionPreference='Stop'
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Iso=(Resolve-Path -LiteralPath $Iso).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
$work=New-Item -ItemType Directory -Force -Path "$PSScriptRoot/build/saves-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
Push-Location $work.FullName
try {
    function Invoke-SaveReplay([string]$Project,[string]$Name,[int]$Frames) {
        & $runner --project $Project $Core --files (Split-Path -LiteralPath $Iso) --files $work.FullName --gpu --cache-dir cache --frames $Frames --dump "RAM=$Name.ram" --screenshot "$($Frames-1)=$Name.tga" --export-savedata $Name *> "$Name.log"
        if ($LASTEXITCODE -or (Select-String -Path "$Name.log" -Pattern 'NGB boot:') -or !(Select-String -Path "$Name.log" -SimpleMatch "frames=$Frames")) {
            throw "Replay failed. See $work\$Name.log"
        }
        if (!(Test-Path "$Name/5443000D.ngbs")) {throw "No save in $work\$Name"}
    }
    $movie="$PSScriptRoot/tests/chapter1.txt"
    & $runner --new-project clean.chimeraProject $Core --file "disc=$Iso" --movie $movie
    if ($LASTEXITCODE) {throw 'Cannot create clean project'}
    Invoke-SaveReplay clean.chimeraProject clean 620
    Compress-Archive -LiteralPath clean/5443000D.ngbs -DestinationPath seed.zip
    & $runner --new-project seeded.chimeraProject $Core --file "disc=$Iso" --file "savedata=$work\seed.zip" --movie $movie
    if ($LASTEXITCODE) {throw 'Cannot create seeded project'}
    foreach($name in 'first','second') {
        Invoke-SaveReplay seeded.chimeraProject $name 120
        if (!(Select-String -Path "$name.log" -Pattern 'NGB imported .*system.dat slot [0-9]+')) {throw 'Missing system.dat'}
    }
    if ((Get-FileHash clean/5443000D.ngbs).Hash -ne (Get-FileHash first/5443000D.ngbs).Hash) {throw 'Unexpected change to initial save'}
    foreach($suffix in '/5443000D.ngbs','.ram','.tga') {
        $hash=(Get-FileHash "first$suffix").Hash
        if($hash -ne (Get-FileHash "second$suffix").Hash) {throw "Mismatch $suffix"}
        Write-Output "Same $suffix $hash"
    }
    Write-Output $work.FullName
} finally {
    Pop-Location
}

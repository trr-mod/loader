# Builds the loader and the mods into dist\, laid out like the game's folder. The first time it downloads the compiler
# (tools\get-toolchain.ps1).
#   .\build.ps1          build
#   .\build.ps1 -Test    build, then run the tests. Some need the game's own DLLs: they are copied to build\run-... from
#                        -Game; the game's folder is only read. What is missing is skipped, and said.
param(
    [switch]$Test,
    [string]$Game = "${env:ProgramFiles(x86)}\Steam\steamapps\common\Tomb Raider I-III Remastered"
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$bin = & "$PSScriptRoot\tools\get-toolchain.ps1"
$env:PATH = "$bin;$env:PATH"

$dirs = @('dist\1\mods', 'dist\2\mods', 'dist\3\mods', 'build\tests', 'build\obj\loader', 'build\obj\core', 'build\obj\menu',
          'build\obj\common', 'build\obj\tests\rows', 'build\obj\tools\xmap', 'build\tools')
# (mods\ is only there when somebody tries a mod in it: README.md)
$mods = @(Get-ChildItem mods -Directory -ErrorAction Ignore)
$dirs += $mods | ForEach-Object { "build\obj\mods\$($_.Name)" }
$dirs | ForEach-Object { New-Item -ItemType Directory -Force $_ | Out-Null }

# The texts first: a wrong one is found before anything is built.
& "$PSScriptRoot\tools\check-lang.ps1" lang (Get-ChildItem core\strings.h, core\*.cpp, menu\menu.rc)
if ($LASTEXITCODE) { exit 1 }
foreach ($m in $mods + (Get-Item tests\rows) | Where-Object { Test-Path "$_\lang" }) {
    & "$PSScriptRoot\tools\check-lang.ps1" "$m\lang" (Get-ChildItem "$m\*" -Include *.cpp, *.h, *.rc)
    if ($LASTEXITCODE) { exit 1 }
}
& "$PSScriptRoot\tools\version.ps1" | Out-Null   # (it stops if the version is not the same everywhere)
$goal = if ($Test) { 'tests' } else { 'all' }
& mingw32-make --no-print-directory -O "-j$env:NUMBER_OF_PROCESSORS" $goal
if ($LASTEXITCODE) { Write-Host 'BUILD FAILED' -ForegroundColor Red; exit 1 }
foreach ($n in 1, 2, 3) { Copy-Item loader.ini "dist\$n\loader.ini" }
foreach ($n in 2, 3) { Copy-Item dist\1\trml.dll "dist\$n\trml.dll" }
foreach ($m in @('core-menu') + @($mods | ForEach-Object Name)) { foreach ($n in 2, 3) { Copy-Item "dist\1\mods\$m.dll" "dist\$n\mods\$m.dll" } }
Write-Host 'built: dist\'
if (-not $Test) { exit 0 }

# Each test is a program of its own with its own folder: they run at the same time. Every run gets a new build\run-...
# (nothing is deleted here; build\ can be thrown away at any time).
$scratch = "$PSScriptRoot\build\run-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
New-Item -ItemType Directory $scratch | Out-Null
$supported = @{ 1 = '979990F9', '5BB06D27'; 2 = 'C91E8FE7', '961B9E39'; 3 = '067A1861', '76F41250' }   # how the SHA-256 of the supported builds starts, Steam's and GOG's (common\games.h has all of it)
$own = foreach ($n in 1, 2, 3) {
    # (with a loader installed the game's own file is tombN_orig.dll)
    $f = @("$Game\$n\tomb${n}_orig.dll", "$Game\$n\tomb$n.dll") | Where-Object { Test-Path $_ } |
        Where-Object { $sum = (Get-FileHash $_ -Algorithm SHA256).Hash; $supported[$n] | Where-Object { $sum.StartsWith($_) } } | Select-Object -First 1
    if ($f) { Copy-Item $f "$scratch\original$n.dll"; $n }
}
function Skip($what) { Write-Host "SKIPPED: $what (not found in $Game; give the game's folder with -Game)" -ForegroundColor Yellow }
$runs = @()
function Add-Run($name, $test, $case) { $script:runs += @{ Name = $name; File = "$PSScriptRoot\build\tests\${test}_test.exe"; Args = $case } }
'menu', 'views' | ForEach-Object { Add-Run $_ $_ }
Add-Run 'window' 'window' $(if ($own -contains 1) { "`"$Game\1`"" })
foreach ($n in 1, 2, 3) {
    if ($own -notcontains $n) { Skip "the tests on Tomb Raider ${n}: a supported tomb$n.dll"; continue }
    Add-Run "game-$n" 'game' @("$n", "`"$Game\$n`"")
    'normal', 'nomenu', 'altered' | ForEach-Object { Add-Run "loader-$n-$_" 'loader' @("$n", $_) }
}
if ($own -contains 1) { 'nothing', 'alone', 'badmods' | ForEach-Object { Add-Run "loader-$_" 'loader' @('1', $_) } }
if ($own.Count -eq 3) { Add-Run 'loader-three' 'loader' @('1', 'three') } else { Skip 'the three games together: their DLLs' }
# Every page in every language. The mods too, those that are beside this one and built; the pictures stay in build\run-...
function Get-Built($files) { $files | Where-Object { $_ -and (Test-Path $_) } | ForEach-Object { "`"$((Resolve-Path $_).Path)`"" } }
$pages = @(Get-Built "$PSScriptRoot\dist\1\mods\core-menu.dll", "$PSScriptRoot\build\tests\rows.dll") +
    @(Get-Built ('map', 'cheats', 'flashlight' | ForEach-Object { "$PSScriptRoot\..\tr-mod-$_\dist\1\mods\$_.dll" }))
$more = @(Get-Built ('hud', 'levels', 'outfits' | ForEach-Object { Get-Item "$PSScriptRoot\..\tr-mod-$_\dist\1\mods\*.dll" -ErrorAction Ignore }))   # (they need a game's DLL)
0, 5, 10, 15 | ForEach-Object { Add-Run "pages-$_" 'pages' (@("$_", '5', '0') + $pages) }   # (five languages each)
# The same as they look with the old graphics: I and II have the same letters, but for their colours (one language is enough), III has others.
foreach ($n in 1, 2, 3) {
    if ($own -notcontains $n) { Skip "the pages with the old graphics of Tomb Raider ${n}"; continue }
    $(if ($n -eq 2) { 3 } else { 0, 5, 10, 15 }) | ForEach-Object {
        Add-Run "pages-old$n-$_" 'pages' (@("$_", $(if ($n -eq 2) { '1' } else { '5' }), "`"$n=$Game\$n`"") + $pages + $more)
    }
}
# The template makes a mod that builds and runs in this loader.
$runs += @{ Name = 'template'; File = (Get-Process -Id $PID).Path
            Args = @('-NoProfile', '-File', "`"$PSScriptRoot\tests\template_test.ps1`"", '-Game', "`"$Game`"") }
# The tool that finds the addresses of another build of the game, on two builds of a small program of its own.
$runs += @{ Name = 'xmap'; File = (Get-Process -Id $PID).Path; Args = @('-NoProfile', '-File', "`"$PSScriptRoot\tests\xmap_test.ps1`"") }

$running = foreach ($r in $runs) {
    $dir = "$scratch\$($r.Name)"
    New-Item -ItemType Directory $dir | Out-Null
    $a = @{ FilePath = $r.File; WorkingDirectory = $dir; PassThru = $true
            RedirectStandardOutput = "$dir\out.txt"; RedirectStandardError = "$dir\err.txt"; WindowStyle = 'Hidden' }
    if ($r.Args) { $a.ArgumentList = $r.Args }
    $p = Start-Process @a
    $null = $p.Handle   # (else the exit code is lost)
    @{ Name = $r.Name; Process = $p; Dir = $dir }
}
$bad = 0
foreach ($t in $running) {
    if (-not $t.Process.WaitForExit(60000)) { $t.Process.Kill($true); $t.Process.WaitForExit(); $code = 'no end after 60 s' }
    else { $code = $t.Process.ExitCode }
    if ($code -eq 0) { Write-Host "ok      $($t.Name): $(Get-Content "$($t.Dir)\out.txt" -Tail 1)" -ForegroundColor Green }
    else {
        ++$bad
        Write-Host "FAILED  $($t.Name) ($code)" -ForegroundColor Red
        Get-Content "$($t.Dir)\out.txt", "$($t.Dir)\err.txt"
    }
}
if ($bad) { exit 1 }

# A mod made from template\ builds and runs in the loader just built. Run by build.ps1 -Test in an empty folder.
param([string]$Game)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$here = (Get-Location).Path
$checks = 0; $failed = 0
function Check($ok, $what) { ++$script:checks; if (-not $ok) { ++$script:failed; "failed: $what" } }
function New-Mod { & "$root\tools\new-mod.ps1" -To $here @args *>&1 | Out-Null }

foreach ($wrong in 'Torch', '1torch', 'my-mod', '..\x', 'menu') {
    $refused = $false
    try { New-Mod -Name $wrong } catch { $refused = $true }
    Check $refused "the name '$wrong' is refused"
}
Check (-not (Get-ChildItem $here -Directory)) 'a refused name leaves nothing behind'
New-Mod -Name 'my_torch' -Author 'Someone'
$dir = "$here\tr-mod-my_torch"
$again = $false
try { New-Mod -Name 'my_torch' } catch { $again = $true }
Check $again 'a folder that is there is not written over'
$files = Get-ChildItem $dir -Recurse -File -Force | Where-Object FullName -NotLike '*\.git\*'
foreach ($f in $files) { Check (-not (Select-String -Path $f.FullName -Pattern '@[A-Z]+@' -CaseSensitive -Quiet)) "a placeholder left in $($f.Name)" }
foreach ($f in 'src\my_torch.cpp', 'src\my_torch.rc', 'sdk\trml.h', 'sdk\trml.hpp', 'sdk\LICENSE', 'tools\get-toolchain.ps1', 'tools\check-lang.ps1', 'lang\it.txt',
               'tests\check.h', 'tools\version.ps1', 'tools\package.ps1', '.github\workflows\release.yml', '.gitignore', '.gitattributes', 'README.md') { Check (Test-Path "$dir\$f") "$f is there" }
Check ((Get-Content "$dir\src\my_torch.cpp" -Raw).Contains('TRML_MOD("my_torch", "My torch", "0.1", "Someone", TRML_GAME_TR1 | TRML_GAME_TR2 | TRML_GAME_TR3, TRML_BUILD_STEAM | TRML_BUILD_GOG)')) 'its names'

$out = & (Get-Process -Id $PID).Path -NoProfile -File "$dir\build.ps1" -Test -Game $Game -Loader "$root\dist" *>&1 | Out-String
Check ($LASTEXITCODE -eq 0 -and -not (1, 2, 3 | Where-Object { -not (Test-Path "$dir\dist\$_\mods\my_torch.dll") })) 'it builds'
Check ($out -match 'ok      loaded-1' -and $out -match 'ok      loaded-2' -and $out -match 'ok      loaded-3' -or $out -match 'SKIPPED: the mod in the loader') 'it runs in the loader'
Check ($out -notmatch 'warning|downloading') 'no warnings, no download'
if ($failed) { $out }
"$checks checks, $failed failed$(if ($out -match 'SKIPPED') { ' (not tried in the loader: no game)' })"
exit [int]($failed -gt 0)

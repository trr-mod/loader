# Makes the repository of a new mod beside this one, from template\: it builds at once, and its mod has a page in the menu.
#   .\tools\new-mod.ps1 -Name torch [-Title 'Torch'] [-Author me] [-To <the folder to make it in>]
param(
    [Parameter(Mandatory)][string]$Name,    # a-z 0-9 _: the mod's id, its DLL and, after tr-mod-, its folder
    [string]$Title,                         # as the menu shows it
    [string]$Author = '',
    [string]$To
)
$ErrorActionPreference = 'Stop'
$loader = Split-Path $PSScriptRoot
if (-not $To) { $To = Split-Path $loader }
if ($Name -cnotmatch '^[a-z][a-z0-9_]{0,30}$') { throw "-Name: a letter first, then only a-z, 0-9 and _, 31 at most (got '$Name')" }
if ($Name -in 'loader', 'menu', 'demo') { throw "-Name: '$Name' is a name of the loader's own" }
if (-not $Title) { $Title = $Name.Substring(0, 1).ToUpper() + $Name.Substring(1).Replace('_', ' ') }
foreach ($t in $Title, $Author) { if ($t -match '["\\\r\n@]') { throw "-Title, -Author: no quotes, backslashes or @ (got '$t')" } }
$dir = Join-Path $To "tr-mod-$Name"
if (Test-Path $dir) { throw "$dir is already there: nothing was changed" }

$version = (Select-String -Path "$loader\common\util.h" -Pattern 'TRML_VERSION L"([\d.]+)"').Matches[0].Groups[1].Value
$from = "$loader\template"
foreach ($f in Get-ChildItem $from -Recurse -File -Force) {
    $out = Join-Path $dir ([IO.Path]::GetRelativePath($from, $f.FullName).Replace('NAME', $Name))
    New-Item -ItemType Directory -Force (Split-Path $out) | Out-Null
    $text = [IO.File]::ReadAllText($f.FullName)
    $text = $text.Replace('@NAME@', $Name).Replace('@TITLE@', $Title).Replace('@AUTHOR@', $Author).Replace('@LOADER@', $version)
    [IO.File]::WriteAllText($out, $text)
}
# What every mod's repository has alike comes from the loader's own files, so there is one of each to look after.
New-Item -ItemType Directory -Force "$dir\sdk" | Out-Null
Copy-Item "$loader\sdk\trml.h", "$loader\sdk\trml.hpp", "$loader\LICENSE" "$dir\sdk"
Copy-Item "$loader\tests\check.h" "$dir\tests"
Copy-Item "$loader\tools\get-toolchain.ps1", "$loader\tools\check-lang.ps1", "$loader\tools\version.ps1", "$loader\tools\package.ps1" "$dir\tools"
New-Item -ItemType Directory -Force "$dir\.github\workflows" | Out-Null
Copy-Item "$loader\.github\workflows\release.yml" "$dir\.github\workflows"
Copy-Item "$loader\.gitattributes", "$loader\.gitignore" $dir

if (Get-Command git -ErrorAction Ignore) {
    & git init -q -b main $dir
    if ($LASTEXITCODE) { Write-Host 'git init failed: the folder is complete, but not a repository yet' -ForegroundColor Yellow }
} else { Write-Host 'no git here: the folder is complete, but not a repository yet' -ForegroundColor Yellow }
Write-Host "made: $dir"
Write-Host "next: .\build.ps1 -Test in there, then src\$Name.cpp and README.md; choose a licence too"

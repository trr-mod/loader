# For when the game is built again (an update, another store): finds in the new build what the loader and the mods know by
# its address in the old one, and tells which registers the callers of a function keep across the call. It builds
# tools\xmap (the program that does it), makes the listings that it reads, and runs it. docs\game-builds.md says how to read
# the answers.
#   .\tools\xmap.ps1 -From <game> -To <game> -Game 1 -Addresses '5AF50 hurt_lara', '299D0 lara_control'
#   .\tools\xmap.ps1 -From <game> -To <game> -Game 1 -File addresses.txt [-Code] [-Stats] [-Tsv]
#   .\tools\xmap.ps1 -Kept -In <game> -Game 1 -Addresses 3BE60        (or -All)
# <game> is the game's folder, or one file. Nothing is written there: the listings are kept in build\xmap.
[CmdletBinding(DefaultParameterSetName = 'Map')]
param(
    [Parameter(ParameterSetName = 'Map', Mandatory)][string]$From,     # the build whose addresses are known
    [Parameter(ParameterSetName = 'Map', Mandatory)][string]$To,       # the build to find them in
    [Parameter(ParameterSetName = 'Kept', Mandatory)][switch]$Kept,
    [Parameter(ParameterSetName = 'Kept', Mandatory)][string]$In,
    [ValidateSet('1', '2', '3', 'exe')][string]$Game = '1',            # which file of a folder: tomb1.dll... or tomb123.exe
    [string[]]$Addresses = @(),                                        # hexadecimal, each with a label after a space if wanted
    [Parameter(ParameterSetName = 'Map')][string]$File,                # the same, a line each; lines that begin with ; are passed over
    [Parameter(ParameterSetName = 'Map')][string]$Names,               # the PDB of -To; if not given, the one in its folder pdb\ (GOG has it)
    [Parameter(ParameterSetName = 'Map')][switch]$Code,                # the instructions around each address, side by side
    [Parameter(ParameterSetName = 'Map')][switch]$Stats,               # how much of the code was found
    [Parameter(ParameterSetName = 'Map')][switch]$Tsv,                 # for another program to read
    [Parameter(ParameterSetName = 'Kept')][switch]$All,                # every direct call of the file: the totals
    [string]$Cache                                                     # where the listings are kept
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (-not $Cache) { $Cache = "$root\build\xmap" }
$bin = & "$PSScriptRoot\get-toolchain.ps1"

# The game's own file in a folder (with a loader installed it is tombN_orig.dll), or the file given.
function Get-Program([string]$where) {
    if (Test-Path -LiteralPath $where -PathType Leaf) { return (Resolve-Path -LiteralPath $where).Path }
    $names = if ($Game -eq 'exe') { , 'tomb123.exe' } else { "$Game\tomb${Game}_orig.dll", "$Game\tomb$Game.dll" }
    $found = $names | ForEach-Object { Join-Path $where $_ } | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (-not $found) { throw "no $($names -join ' or ') in '$where': give the game's folder, or the file itself" }
    (Resolve-Path -LiteralPath $found).Path
}

# What a tool of the compiler writes about a file, made once: the name has the start of the file's SHA-256 in it, so another
# build of the same name gets its own. Written beside first and renamed, so that a run that is stopped leaves no half of it.
function Get-Dump([string]$file, [string]$extension, [string]$tool, [string[]]$options) {
    $sum = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.Substring(0, 16).ToLower()
    $out = Join-Path $Cache "$([IO.Path]::GetFileName($file))-$sum.$extension"
    if (Test-Path -LiteralPath $out) { return $out }
    New-Item -ItemType Directory -Force $Cache | Out-Null
    $part = "$out.$PID.part"
    $p = Start-Process -FilePath "$bin\$tool.exe" -ArgumentList ($options + "`"$file`"") -NoNewWindow -Wait -PassThru `
        -RedirectStandardOutput $part -RedirectStandardError "$part.err"
    $said = Get-Content -LiteralPath "$part.err" -Raw
    Remove-Item -LiteralPath "$part.err"
    if ($p.ExitCode) { Remove-Item -LiteralPath $part; throw "$tool cannot read ${file}: $said" }
    Move-Item -LiteralPath $part $out -Force
    $out
}
function Get-Listing([string]$file) {
    Get-Dump $file 'asm' 'llvm-objdump' '-d', '--no-show-raw-insn', '--x86-asm-syntax=intel', '--print-imm-hex', '-j', '.text'
}

# The program itself: built here like the rest of the repository, and again whenever its source changes.
$env:PATH = "$bin;$env:PATH"
New-Item -ItemType Directory -Force "$root\build\obj\tools\xmap", "$root\build\tools" | Out-Null
$said = & mingw32-make --no-print-directory -C $root "-j$env:NUMBER_OF_PROCESSORS" build/tools/xmap.exe 2>&1
if ($LASTEXITCODE) { $said | Write-Host; throw 'tools\xmap does not build' }
$xmap = "$root\build\tools\xmap.exe"

# '5AF50 hurt_lara' is 5AF50=hurt_lara for the program.
$queries = @($Addresses | ForEach-Object { $address, $label = $_.Trim() -split '\s+', 2; if ($label) { "$address=$label" } else { $address } })
if ($Kept) {
    if ($All.IsPresent -eq ($queries.Count -gt 0)) { throw 'give -Addresses, the functions to look at, or -All' }
    $file = Get-Program $In
    $options = @('kept', $file, (Get-Listing $file)) + $(if ($All) { '--all' } else { $queries })
} else {
    if (-not $queries -and -not $File -and -not $Stats) { throw 'give -Addresses or -File: what to look for' }
    $a = Get-Program $From
    $b = Get-Program $To
    $options = @('map', $a, (Get-Listing $a), $b, (Get-Listing $b))
    if (-not $Names -and (Test-Path -LiteralPath $To -PathType Container)) {
        $beside = Join-Path $To "pdb\$([IO.Path]::GetFileNameWithoutExtension($b) -replace '_orig$').pdb"
        if (Test-Path -LiteralPath $beside) { $Names = $beside }
    }
    if ($Names) { $options += '--names', (Get-Dump (Resolve-Path -LiteralPath $Names).Path 'sym' 'llvm-pdbutil' 'dump', '-publics', '-globals', '-symbols') }
    if ($File) { $options += '--queries', (Resolve-Path -LiteralPath $File).Path }
    if ($Code) { $options += '--asm' }
    if ($Stats) { $options += '--stats' }
    if ($Tsv) { $options += '--tsv' }
    $options += $queries
}
& $xmap @options
exit $LASTEXITCODE

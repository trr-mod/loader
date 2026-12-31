# tools\xmap.ps1 finds in another build what it should, on a program made for it (tests\xmap\sample.cpp): built twice,
# everything in it exported, so that where each thing is in both builds is known from the files themselves. Needs no game.
# Run by build.ps1 -Test in an empty folder.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$here = (Get-Location).Path
$checks = 0; $failed = 0
function Check($ok, $what) { ++$script:checks; if (-not $ok) { ++$script:failed; "failed: $what" } }
$bin = & "$root\tools\get-toolchain.ps1"

# The two builds, with what says where their things are: the exports of each, and the second one's PDB.
function Build($name, $more) {
    & "$bin\x86_64-w64-mingw32-clang++.exe" -std=c++20 -O2 -g -gcodeview -nostdlib -shared "-Wl,--pdb=$here\$name.pdb,--no-insert-timestamp" @more `
        -o "$here\$name.dll" "$PSScriptRoot\xmap\sample.cpp" 2>&1 | Out-String
    if ($LASTEXITCODE) { throw "the sample does not build ($name)" }
}
function Get-Exports($dll) {
    $all = @{}
    $name = $null
    foreach ($line in & "$bin\llvm-readobj.exe" --coff-exports $dll) {
        if ($line -match '^\s*Name: (\S+)') { $name = $Matches[1] }
        elseif ($line -match '^\s*RVA: 0x([0-9A-Fa-f]+)' -and $name) { $all[$name] = [Convert]::ToUInt32($Matches[1], 16); $name = $null }
    }
    $all
}
function Invoke-Xmap { & "$root\tools\xmap.ps1" -Cache "$here\cache" @args 2>&1 | ForEach-Object { "$_" } }

$said = (Build 'old' @()) + (Build 'new' @('-DOTHER'))
Check (-not $said.Trim()) "the sample builds without a word: $said"
$old = Get-Exports "$here\old.dll"
$new = Get-Exports "$here\new.dll"
Check ($old.Count -ge 14 -and $new.Count -eq $old.Count + 2) 'the second build has two things more'
Check (@($old.Keys | Where-Object { $old[$_] -ne $new[$_] }).Count -ge $old.Count - 2) 'and nearly everything somewhere else'

# Every address of the first build, asked for by its name.
$asked = $old.Keys | Sort-Object | ForEach-Object { '{0:X} {1}' -f $old[$_], $_ }
$lines = @(Invoke-Xmap -From "$here\old.dll" -To "$here\new.dll" -Names "$here\new.pdb" -Tsv -Addresses $asked)
Check ($LASTEXITCODE -eq 0 -and $lines.Count -eq $old.Count) "an answer for each address: $($lines -join ' / ')"
$answers = @{}
foreach ($l in $lines) {
    $from, $to, $label, $verdict, $how, $name, $note, $refsOld, $refsNew = $l -split "`t"
    $answers[$label] = @{ To = $to; Verdict = $verdict; How = $how; Name = $name; RefsOld = $refsOld; RefsNew = $refsNew }
}
foreach ($n in $old.Keys | Sort-Object) {
    $a = $answers[$n]
    Check ($a -and $a.To -eq ('0x{0:X}' -f $new[$n])) "$n is found where it is: $($a.To), $($a.How)"
    Check ($a -and $a.Name -eq $n) "$n is called so in the PDB: $($a.Name)"
}
# How sure: the same code is; the function that does more in the second build is to be looked at, and so is a guess.
foreach ($n in 'clamp', 'sum', 'fill', 'leaf', 'counter', 'limit', 'table') { Check ($answers[$n].Verdict -in 'sure', 'bytes') "$n is sure: $($answers[$n].Verdict)" }
Check ($answers['changed'].Verdict -eq 'check' -and $answers['changed'].How -match 'CHANGED') "changed is not the same: $($answers['changed'].How)"
Check ($answers['never_used'].How -match 'between|GUESS') "never_used is found by its neighbours: $($answers['never_used'].How)"
Check ($answers['clamp'].RefsOld -eq '2/0/0' -and $answers['clamp'].RefsNew -eq '2/0/0') "clamp is called twice in both: $($answers['clamp'].RefsOld), $($answers['clamp'].RefsNew)"
Check ($answers['counter'].RefsOld -eq '') 'no such count for data'

# The other ways to ask and to be answered.
"; a comment`n$('{0:X}' -f $old['fill'])   fill`n`n0x$('{0:X}' -f $old['table'])" | Set-Content "$here\ask.txt"
$text = @(Invoke-Xmap -From "$here\old.dll" -To "$here\new.dll" -File "$here\ask.txt" -Code -Stats)
Check (($text | Where-Object { $_ -match "^(  |~ ) fill\s+[0-9A-F]{6} -> $('0x{0:X}' -f $new['fill'])\b" }).Count -eq 1) "the answer as a person reads it: $($text -join ' / ')"
Check (($text | Where-Object { $_ -match '\|' -and $_ -match '^\t' }).Count -ge 10) 'with the code of both beside each other'
Check (($text | Where-Object { $_ -match '^matched \d+ of \d+ units of A' }).Count -eq 1) 'and how much was found'
Check ((Get-ChildItem "$here\cache" -Filter *.asm).Count -eq 2 -and (Get-ChildItem "$here\cache" -Filter *.sym).Count -eq 1) 'the listings are made once'

# The registers kept across a call.
$kept = @(Invoke-Xmap -Kept -In "$here\old.dll" -Addresses ('{0:X}' -f $old['leaf']), ('{0:X}' -f $old['leaf_changing']))
Check ($kept.Count -eq 2 -and $kept[0] -match ('{0:X6} call at [0-9A-F]{{6}}: kept r10$' -f $old['leaf'])) "r10 is kept across leaf: $($kept -join ' / ')"
Check ($kept.Count -eq 2 -and $kept[1] -match ('{0:X6} call at [0-9A-F]{{6}}: kept -$' -f $old['leaf_changing'])) 'and not across the one that changes it'
$all = @(Invoke-Xmap -Kept -In "$here\old.dll" -All)
Check ($all.Count -eq 1 -and $all[0] -match '^\d+ call sites, 1 with a register kept across \(1 of them not xmm\): r10 1$') "the totals: $($all -join ' / ')"

# What is wrong is said, and nothing is answered.
$wrong = @(Invoke-Xmap -From "$here\old.dll" -To "$here\new.dll" -Addresses 'here')
Check ($LASTEXITCODE -eq 2 -and ($wrong -join ' ') -match "not an address: 'here'") "a word is no address: $($wrong -join ' / ')"
$listing = (Get-ChildItem "$here\cache" -Filter 'new.dll-*.asm').FullName
$wrong = @(& "$root\build\tools\xmap.exe" map "$here\ask.txt" $listing "$here\new.dll" $listing 1000 2>&1 | ForEach-Object { "$_" })
Check ($LASTEXITCODE -eq 2 -and ($wrong -join ' ') -match 'not a 64-bit Windows program') "a text is no program: $($wrong -join ' / ')"
$wrong = @(& "$root\build\tools\xmap.exe" map "$here\old.dll" $listing "$here\new.dll" "$here\ask.txt" 1000 2>&1 | ForEach-Object { "$_" })
Check ($LASTEXITCODE -eq 2 -and ($wrong -join ' ') -match 'is it the listing of this file') "nor a listing: $($wrong -join ' / ')"
foreach ($bad in @{ From = "$here\none"; To = "$here\new.dll"; Addresses = '1000' }, @{ From = "$here\ask.txt"; To = "$here\new.dll"; Addresses = '1000' },
               @{ From = "$here\old.dll"; To = "$here\new.dll" }, @{ Kept = $true; In = "$here\old.dll" }) {
    $refused = $false
    try { & "$root\tools\xmap.ps1" -Cache "$here\cache" @bad *>&1 | Out-Null } catch { $refused = $true }
    Check $refused "refused: $($bad.Keys -join ', ')"
}

"$checks checks, $failed failed"
exit [int]($failed -gt 0)

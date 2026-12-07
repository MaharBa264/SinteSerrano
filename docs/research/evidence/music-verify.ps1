$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) -Parent
$manifest = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'music-upstream-manifest.json') -Raw | ConvertFrom-Json
$excerpts = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'music-source-excerpts.json') -Raw | ConvertFrom-Json
$layers = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'music-layers.json') -Raw | ConvertFrom-Json
$licenses = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'music-license-observations.json') -Raw | ConvertFrom-Json
function Assert-That([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
    Write-Output ('OK ' + $Message)
}
Write-Output ('UTC ' + [DateTime]::UtcNow.ToString('o'))
Write-Output ('Entorno PowerShell ' + $PSVersionTable.PSVersion + '; ' + [Environment]::OSVersion)
Write-Output 'Comando: & .\docs\research\evidence\music-verify.ps1'
Write-Output ('Base SinteSerrano ' + $manifest.local_base)
Write-Output 'Alcance: consistencia documental y observaciones estaticas; NO compila ni ejecuta upstream.'
Assert-That ($manifest.local_base -eq 'ea492ac0f163447bcb17f793b82807378b35afde') 'base documental fijada'
foreach ($u in $manifest.upstreams) {
    Assert-That (-not $u.truncated) ($u.name + ' arbol completo declarado por API')
    $blobs = @($u.entries | Where-Object type -eq 'blob')
    $expected = if ($u.name -eq 'NACHTFAHRT') { 246 } else { 477 }
    Assert-That ($blobs.Count -eq $expected) ($u.name + ' blobs: ' + $blobs.Count)
    Assert-That (@($u.entries | Where-Object { $_.sha -notmatch '^[0-9a-f]{40}$' }).Count -eq 0) ($u.name + ' SHAs validos')
    foreach ($collection in @($excerpts, $layers)) {
        $group = $collection.upstreams | Where-Object name -eq $u.name
        Assert-That ($group.commit -eq $u.commit) ($u.name + ' extractos fijados al commit')
        foreach ($f in $group.files) {
            $entry = $blobs | Where-Object path -eq $f.path
            Assert-That ($entry.sha -eq $f.blob) ($u.name + ' SHA extracto ' + $f.path)
            foreach ($x in $f.extracts) {
                Assert-That (($x.text -split '\r?\n').Count -eq ($x.last - $x.first + 1)) ($u.name + ' rango ' + $f.path + ':' + $x.first + '-' + $x.last)
            }
        }
    }
}
foreach ($kind in @('same','modified','added','removed')) {
    $expected = @{same=128; modified=99; added=250; removed=19}[$kind]
    Assert-That (@($manifest.blob_comparison.$kind).Count -eq $expected) ('comparacion ' + $kind + ': ' + $expected)
}
Assert-That ($manifest.blob_comparison.same -contains 'firmware/src/dsp/seq.c') 'seq.c identico por blob'
Assert-That ($manifest.blob_comparison.same -contains 'firmware/src/dsp/seq.h') 'seq.h identico por blob'
Assert-That ($manifest.blob_comparison.same -contains 'docs/BASELINE.md') 'BASELINE historico identico por blob'
foreach ($u in $excerpts.upstreams) {
    $engine = ($u.files | Where-Object path -eq 'firmware/src/dsp/amb.c').extracts.text -join "`n"
    Assert-That ($engine.Contains('sixteenth & 15u')) ($u.name + ' limite global 16 semicorcheas')
    Assert-That ($engine.Contains('EN_SR * 60.0f / ((float)par[P_TEMPO] * 4.0f)')) ($u.name + ' tempo en negras')
    Assert-That ($engine.Contains('if (c >= 3)')) ($u.name + ' captura exige tres notas')
}
$report = Get-Content -LiteralPath (Join-Path $root 'docs/research/music.md') -Raw
foreach ($id in 1..16) {
    $rid = 'R{0:D2}' -f $id
    Assert-That ($report.Contains('| ' + $rid + ' |')) ('gap documentado ' + $rid)
}
foreach ($match in [regex]::Matches($report, '\]\((evidence/music-[^)]+)\)')) {
    Assert-That (Test-Path -LiteralPath (Join-Path (Join-Path $root 'docs/research') $match.Groups[1].Value)) ('enlace local ' + $match.Groups[1].Value)
}
Assert-That ($licenses.primary_sources.Count -eq 4) 'fuentes primarias externas registradas'
Write-Output 'RESULTADO: verificacion estatica documental completada; pruebas funcionales upstream no ejecutadas.'


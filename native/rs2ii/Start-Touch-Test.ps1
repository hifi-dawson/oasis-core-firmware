param([switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$taskRoot = $PSScriptRoot
$pythonPath = $env:OASIS_PYTHON
if (-not $pythonPath) { $pythonPath = (Get-Command python -ErrorAction Stop).Source }
if (-not (Test-Path -LiteralPath $pythonPath)) { throw "Python runtime not found: $pythonPath" }
Write-Host 'Oasis Core native UI test: demo media, no audio, no firmware changes.'
if ($CheckOnly) {
    & $pythonPath (Join-Path $taskRoot 'device.py') check
    exit $LASTEXITCODE
}
Write-Host 'Keep the RS2 II awake with playback paused. The touch trial lasts 38 seconds.'
& $pythonPath (Join-Path $taskRoot 'device.py') interactive --ready
exit $LASTEXITCODE

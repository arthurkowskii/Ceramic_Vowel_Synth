param([string]$Cli = 'arduino-cli')
$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot '..\AMEN_MINI\firmware_midi\teensy\amen_midi'
$tmp = Join-Path $env:LOCALAPPDATA ("Temp\opencode\ceramic-" + [guid]::NewGuid())
& $Cli compile --fqbn teensy:avr:teensy41:usb=serialmidi --output-dir $tmp $src
if ($LASTEXITCODE) { throw 'Compilation AMEN echouee' }
Copy-Item "$tmp\amen_midi.ino.hex" "$PSScriptRoot\AMEN_Ceramic.hex"
Write-Output $tmp

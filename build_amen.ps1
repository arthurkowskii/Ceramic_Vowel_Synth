param([string]$Cli = 'arduino-cli')
$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot '..\AMEN_MINI\firmware_midi\teensy\amen_midi'
if (!(Test-Path "$src\amen_midi.ino") -or !(Select-String -Quiet -SimpleMatch 'V2.5+CERAMIC (5f07820)' "$src\amen_midi.ino")) {
    throw 'Sources AMEN V2.5+CERAMIC requises. Le HEX existant est conserve.'
}
$tmp = Join-Path $env:LOCALAPPDATA ("Temp\opencode\ceramic-" + [guid]::NewGuid())
& $Cli compile --fqbn teensy:avr:teensy41:usb=serialmidi --output-dir $tmp $src
if ($LASTEXITCODE) { throw 'Compilation AMEN echouee' }
Copy-Item "$tmp\amen_midi.ino.hex" "$PSScriptRoot\AMEN_Ceramic.hex"
Write-Output $tmp

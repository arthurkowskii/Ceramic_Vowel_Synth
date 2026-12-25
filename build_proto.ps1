param([string]$Output = 'Ceramic_Proto.exe')
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $audio = "$env:LOCALAPPDATA\Temp\opencode\ceramic-miniaudio"
    if (!(Test-Path "$audio\miniaudio.h")) {
        New-Item -ItemType Directory -Force $audio | Out-Null
        Invoke-WebRequest 'https://raw.githubusercontent.com/mackron/miniaudio/0.11.25/miniaudio.h' -OutFile "$audio\miniaudio.h"
    }
    if ((Get-FileHash "$audio\miniaudio.h").Hash -ne 'AC7AF4DE748B7E26B777F37E01CEE313A308A7296A3EB080E2906B320CC55C89') { throw 'Version miniaudio incorrecte' }
    $obj = "$audio\ceramic-audio.o"
    $flags = @('-std=c++17','-O2','-DMA_NO_ENCODING','-DMA_NO_FLAC','-DMA_NO_MP3','-DMA_NO_RESOURCE_MANAGER','-DMA_NO_NODE_GRAPH','-DMA_NO_ENGINE')
    if (!(Test-Path $obj) -or (Get-Item "$audio\miniaudio.h").LastWriteTime -gt (Get-Item $obj).LastWriteTime) {
        & g++ @flags -DMINIAUDIO_IMPLEMENTATION -x c++ -c "$audio\miniaudio.h" -o $obj
        if ($LASTEXITCODE) { throw 'Compilation miniaudio echouee' }
    }
    & g++ @flags -Wall -Wextra -isystem $audio proto/main.cpp $obj -static -s -mwindows -o $Output -lwinmm -lole32 -lgdi32 -luser32
    if ($LASTEXITCODE) { throw 'Compilation Proto echouee' }
} finally {
    Pop-Location
}

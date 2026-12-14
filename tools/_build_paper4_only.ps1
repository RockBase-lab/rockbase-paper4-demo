# Build the RockBase Paper4 test-device image, build step only.
#
#   powershell -ExecutionPolicy Bypass -File tools\_build_paper4_only.ps1
#
# Same sdkconfig / build directory as tools\_build_paper4.ps1, but without
# set-target. On an already configured tree set-target adds a fullclean that
# deletes build-paper4/bootloader (195 files), which the safe-delete guard
# blocks. The automatic reconfigure picks up Kconfig and source changes anyway.
$ErrorActionPreference = 'Continue'

$root = 'E:\github\zectrix-note4-epd-demo'
Set-Location $root
& "$root\tools\idf_env.ps1" | Out-Null

$idf = Join-Path $env:IDF_PATH 'tools\idf.py'
$log = Join-Path $root 'build-paper4.log'

"=== build (no set-target) ===" | Out-File -FilePath $log -Encoding utf8
python $idf -D SDKCONFIG=sdkconfig.paper4 -B build-paper4 build *>&1 |
    Out-File -FilePath $log -Append -Encoding utf8
"=== build exit=$LASTEXITCODE ===" | Out-File -FilePath $log -Append -Encoding utf8

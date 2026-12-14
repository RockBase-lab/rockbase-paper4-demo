# Regression build of the default NM-EPD-420-BW board, build step only.
#
#   powershell -ExecutionPolicy Bypass -File tools\_build_default_only.ps1
#
# Same sdkconfig / build directory as tools\_build_default.ps1, but without
# set-target: the Kconfig change is picked up by the automatic reconfigure and
# the existing build tree is reused, so no fullclean is needed.
$ErrorActionPreference = 'Continue'

$root = 'E:\github\zectrix-note4-epd-demo'
Set-Location $root
& "$root\tools\idf_env.ps1" | Out-Null

$idf = Join-Path $env:IDF_PATH 'tools\idf.py'
$log = Join-Path $root 'build-default.log'

"=== build (no set-target) ===" | Out-File -FilePath $log -Encoding utf8
python $idf -D SDKCONFIG=sdkconfig.default-check -B build-default-check build *>&1 |
    Out-File -FilePath $log -Append -Encoding utf8
"=== build exit=$LASTEXITCODE ===" | Out-File -FilePath $log -Append -Encoding utf8

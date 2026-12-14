# Configure and build the RockBase Paper4 test-device image.
#
#   powershell -ExecutionPolicy Bypass -File tools\_build_paper4.ps1
#
# Writes build-paper4.log next to the project; sdkconfig.paper4 and
# build-paper4/ are kept separate from the default NM-EPD-420-BW build.
$ErrorActionPreference = 'Continue'

$root = 'E:\github\zectrix-note4-epd-demo'
Set-Location $root
& "$root\tools\idf_env.ps1" | Out-Null

$idf = Join-Path $env:IDF_PATH 'tools\idf.py'
$log = Join-Path $root 'build-paper4.log'

"=== set-target ===" | Out-File -FilePath $log -Encoding utf8
python $idf -D SDKCONFIG=sdkconfig.paper4 `
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.rockbase-paper4" `
    -B build-paper4 set-target esp32s3 *>&1 | Out-File -FilePath $log -Append -Encoding utf8
$configure = $LASTEXITCODE
"=== set-target exit=$configure ===" | Out-File -FilePath $log -Append -Encoding utf8
if ($configure -ne 0) {
    "=== ABORT: configure failed, not building ===" | Out-File -FilePath $log -Append -Encoding utf8
    exit $configure
}

"=== build ===" | Out-File -FilePath $log -Append -Encoding utf8
python $idf -B build-paper4 build *>&1 | Out-File -FilePath $log -Append -Encoding utf8
"=== build exit=$LASTEXITCODE ===" | Out-File -FilePath $log -Append -Encoding utf8

# Regression build of the default NM-EPD-420-BW board with the SSD1683 panel.
#
#   powershell -ExecutionPolicy Bypass -File tools\_build_default.ps1
#
# Uses its own sdkconfig / build directory so the Paper4 image and this one can
# coexist. Expects no 4-GRAY LAB code and no Paper4 key table in the image.
$ErrorActionPreference = 'Continue'

$root = 'E:\github\zectrix-note4-epd-demo'
Set-Location $root
& "$root\tools\idf_env.ps1" | Out-Null

$idf = Join-Path $env:IDF_PATH 'tools\idf.py'
$log = Join-Path $root 'build-default.log'

"=== set-target ===" | Out-File -FilePath $log -Encoding utf8
python $idf -D SDKCONFIG=sdkconfig.default-check `
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults" `
    -B build-default-check set-target esp32s3 *>&1 | Out-File -FilePath $log -Append -Encoding utf8
$configure = $LASTEXITCODE
"=== set-target exit=$configure ===" | Out-File -FilePath $log -Append -Encoding utf8
if ($configure -ne 0) {
    "=== ABORT: configure failed, not building ===" | Out-File -FilePath $log -Append -Encoding utf8
    exit $configure
}

"=== build ===" | Out-File -FilePath $log -Append -Encoding utf8
python $idf -B build-default-check build *>&1 | Out-File -FilePath $log -Append -Encoding utf8
"=== build exit=$LASTEXITCODE ===" | Out-File -FilePath $log -Append -Encoding utf8

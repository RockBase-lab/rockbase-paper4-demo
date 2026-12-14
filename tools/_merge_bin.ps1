# Produce single-file (merged) firmware images from an existing build tree.
#
#   powershell -ExecutionPolicy Bypass -File tools\_merge_bin.ps1
#
# For every build directory listed below it writes into dist/:
#   * <name>_merged.bin      - bootloader + partition table + app, 0xFF padded
#                              only up to the end of the app image.
#                              Flash with: esptool write_flash 0x0 <file>
#   * <name>_merged_16MB.bin - same layout padded to the full 16 MB flash, for
#                              factory tools that expect a full-size image.
#
# Log: merge-bin.log
$ErrorActionPreference = 'Continue'

$root = 'E:\github\zectrix-note4-epd-demo'
Set-Location $root
& "$root\tools\idf_env.ps1" | Out-Null

$idf = Join-Path $env:IDF_PATH 'tools\idf.py'
$log = Join-Path $root 'merge-bin.log'
$dist = Join-Path $root 'dist'
if (-not (Test-Path $dist)) { New-Item -ItemType Directory -Path $dist | Out-Null }

$version = (Get-Content (Join-Path $root 'version.txt') -Raw).Trim()
"version=$version" | Out-File -FilePath $log -Encoding utf8

# build dir -> output name prefix
$targets = @(
    @{ Dir = 'build-paper4';        Name = 'zectrix_epd_demo_paper4' },
    @{ Dir = 'build-default-check'; Name = 'zectrix_epd_demo_nm_epd_420_bw' }
)

foreach ($t in $targets) {
    $dir = Join-Path $root $t.Dir
    if (-not (Test-Path $dir)) {
        "=== SKIP $($t.Dir): not found ===" | Out-File -FilePath $log -Append -Encoding utf8
        continue
    }

    "=== merge-bin $($t.Dir) ===" | Out-File -FilePath $log -Append -Encoding utf8
    python $idf -B $t.Dir merge-bin *>&1 | Out-File -FilePath $log -Append -Encoding utf8
    $rc = $LASTEXITCODE
    "=== merge-bin exit=$rc ===" | Out-File -FilePath $log -Append -Encoding utf8

    $merged = Join-Path $dir 'merged-binary.bin'
    if ($rc -ne 0 -or -not (Test-Path $merged)) {
        "=== ABORT $($t.Dir): no merged-binary.bin ===" | Out-File -FilePath $log -Append -Encoding utf8
        continue
    }

    $compact = Join-Path $dist ("{0}_v{1}_merged.bin" -f $t.Name, $version)
    Copy-Item -LiteralPath $merged -Destination $compact -Force

    # Full-size image: same three blobs, padded to the whole 16 MB flash.
    $full = Join-Path $dist ("{0}_v{1}_merged_16MB.bin" -f $t.Name, $version)
    python -m esptool --chip esp32s3 merge_bin --format raw --fill-flash-size 16MB `
        --flash_mode dio --flash_freq 80m --flash_size 16MB `
        -o $full `
        0x0 (Join-Path $dir 'bootloader\bootloader.bin') `
        0x8000 (Join-Path $dir 'partition_table\partition-table.bin') `
        0x10000 (Join-Path $dir 'zectrix_epd_demo.bin') *>&1 |
        Out-File -FilePath $log -Append -Encoding utf8
    "=== fill-16MB exit=$LASTEXITCODE ===" | Out-File -FilePath $log -Append -Encoding utf8

    foreach ($f in @($compact, $full)) {
        if (Test-Path $f) {
            $len = (Get-Item $f).Length
            "{0}  {1} bytes" -f $f, $len | Out-File -FilePath $log -Append -Encoding utf8
        }
    }
}

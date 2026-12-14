# Activate the ESP-IDF 5.5.4 environment for this machine.
#
# The installer's venv is idf5.5_py3.11_env while the system python is 3.13,
# so export.sh/export.ps1 would look for idf5.5_py3.13_env and fail. Putting
# the existing venv first on PATH makes the version probe resolve to 3.11.
#
# Usage:  . .\tools\idf_env.ps1   (dot-source so the env stays in the session)
$ErrorActionPreference = 'Continue'

$env:IDF_PATH = 'C:\Espressif\frameworks\esp-idf-v5.5.4'
# Tool installs live in C:\Espressif\tools, the constraints file and the venv in
# C:\Espressif itself, so IDF_TOOLS_PATH is the parent directory.
$env:IDF_TOOLS_PATH = 'C:\Espressif'
$env:IDF_PYTHON_ENV_PATH = 'C:\Espressif\python_env\idf5.5_py3.11_env'
# idf_tools.py refuses to run under MSys/Mingw. Git Bash exports MSYSTEM into
# child processes, so it must be cleared before export.ps1 runs.
if (Test-Path Env:\MSYSTEM) { $env:MSYSTEM = $null }
$env:PATH = 'C:\Espressif\python_env\idf5.5_py3.11_env\Scripts;' + $env:PATH

Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
& "$env:IDF_PATH\export.ps1"

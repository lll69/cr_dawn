$ErrorActionPreference = "Stop"
& ninja.bat -C out/Debug tint_unittests 2>&1 | Tee-Object -FilePath build_tint.log
Write-Output "EXITCODE=$LASTEXITCODE"

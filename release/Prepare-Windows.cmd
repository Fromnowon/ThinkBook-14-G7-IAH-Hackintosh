@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $archive=(Resolve-Path 'Payload/python-win.zip'); if((Get-FileHash $archive -Algorithm SHA256).Hash -ne '4acbed6dd1c744b0376e3b1cf57ce906f9dc9e95e68824584c8099a63025a3c3'){throw 'Python checksum mismatch'}; $dir=Join-Path $env:TEMP ([Guid]::NewGuid().ToString()); try { Expand-Archive -LiteralPath $archive -DestinationPath $dir; & (Join-Path $dir 'python.exe') -IB 'Tools/prepare.py'; $result=$LASTEXITCODE } finally { if(Test-Path $dir){ Remove-Item -LiteralPath $dir -Recurse -Force } }; exit $result"
set "result=%ERRORLEVEL%"
pause
exit /b %result%

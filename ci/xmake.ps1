$ErrorActionPreference = 'Stop'
$zip = "$env:RUNNER_TEMP\xmake.zip"
Invoke-WebRequest 'https://github.com/xmake-io/xmake/releases/download/v3.1.3/xmake-v3.1.3.win64.zip' -OutFile $zip
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne '8F16F3753B4DF38B2F5DC45C106D7FF853DBD8CFFC406B6C70C7EDA909E5EB3F') { throw 'Xmake checksum mismatch' }
Expand-Archive $zip "$env:RUNNER_TEMP\xm"
(Get-ChildItem "$env:RUNNER_TEMP\xm" -Recurse -Filter xmake.exe | Select-Object -First 1).DirectoryName >> $env:GITHUB_PATH

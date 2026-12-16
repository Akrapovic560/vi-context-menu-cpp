# Builds the menu and the launcher, and prepares the files of a GitHub release in .\release\:
#   vi_context_menu.dll, VIContextMenuLauncher.exe and SHA256SUMS (the launcher checks the files against it).
# It does not publish anything. To publish (after reading the files):
#   gh release create v<version> release\* --title "v<version>" --notes "..."
param([Parameter(Mandatory = $true)][string]$Version)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$vcvars = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
cmd.exe /c "`"$vcvars`" >nul && cmake -S . -B build_release -G `"NMake Makefiles`" -DCMAKE_BUILD_TYPE=Release -DVI_VERSION=$Version && cmake --build build_release --target vi_context_menu VIContextMenuLauncher"
if ($LASTEXITCODE -ne 0) { throw 'build failed' }
Remove-Item release -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory release | Out-Null
Copy-Item build_release\vi_context_menu.dll, build_release\VIContextMenuLauncher.exe release\
$sums = Get-ChildItem release | ForEach-Object { '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name }
[IO.File]::WriteAllText("$PWD\release\SHA256SUMS", (($sums -join "`n") + "`n"))
Get-Content release\SHA256SUMS
Write-Host "Files ready in .\release for v$Version"

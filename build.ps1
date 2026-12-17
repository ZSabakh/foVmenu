$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -version '[17,18)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
if (!$vs) { throw 'Install Visual Studio 2022 C++ x64 tools and CMake tools for Windows.' }
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$build = Join-Path $PSScriptRoot 'build'
& $cmake -S $PSScriptRoot -B $build -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_GENERATOR_INSTANCE=$vs"
if ($LASTEXITCODE) { throw 'Configuration failed' }
& $cmake --build $build --config Release
if ($LASTEXITCODE) { throw 'Build failed' }
& $cmake --install $build --config Release --prefix (Join-Path $PSScriptRoot 'dist')
if ($LASTEXITCODE) { throw 'Packaging failed' }

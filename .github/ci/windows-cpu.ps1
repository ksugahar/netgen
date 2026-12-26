param([string]$Root,[string]$Netgen,[string]$NGSolve,[string]$Evidence)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$Root=$Root.Replace('\','/')
New-Item -ItemType Directory -Force "$Root/dist",$Evidence | Out-Null
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Visual Studio 2022 C++ toolchain not found' }
$vsDevCmd = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$dev = cmd /d /c ('call "{0}" -arch=amd64 -host_arch=amd64 -vcvars_ver=14.44 >nul && set' -f $vsDevCmd)
foreach($line in $dev) {
 if($line -match '^([^=]+)=(.*)$') { Set-Item "Env:$($Matches[1])" $Matches[2] }
}
if($env:VCToolsVersion -notlike '14.44.*') { throw 'MSVC 14.44 required' }
$pathMaps = foreach ($path in @($Netgen, $NGSolve, $Root) | Where-Object { $_ } | Select-Object -Unique) {
  $prefix = [IO.Path]::GetFullPath($path).TrimEnd('')
  '"/pathmap:{0}=."' -f $prefix
  '"/d1trimfile:{0}/"' -f $prefix
}
$env:_CL_ = "$env:_CL_ /utf-8 /experimental:deterministic $($pathMaps -join ' ')".Trim()
$env:LINK = "$env:LINK /PDBALTPATH:%_PDB%".Trim()
$env:PYTHONDONTWRITEBYTECODE='1'
$env:PYTHONNOUSERSITE='1'
$env:CMAKE_GENERATOR='Ninja'
$env:CMAKE_PREFIX_PATH="$Root/venv"
py -3.12 -m venv "$Root/venv"
$p="$Root/venv/Scripts/python.exe"
$env:Path="$Root/venv/Scripts;$Root/venv/Library/bin;$env:Path"
& $p -m pip install --only-binary=:all: build==1.3.0 scikit-build-core==0.11.6 cmake==3.31.10 ninja nanobind==3.1.0 netgen-occt-devel==8.0.1.2 pytest pytest-check scipy
$pythonHome=(& $p -c 'import sys; print(sys.base_prefix)').Replace('\','/')
$common=@("-Ccmake.define.Python3_LIBRARY=$pythonHome/libs/python312.lib","-Ccmake.define.Python3_INCLUDE_DIR=$pythonHome/include","-Ccmake.define.CMAKE_MAKE_PROGRAM=$Root/venv/Scripts/ninja.exe","-Ccmake.define.Python3_EXECUTABLE=$p",'-Ccmake.define.USE_CCACHE=OFF')
git -C $Netgen rev-parse HEAD | Set-Content "$Evidence/netgen-sha.txt"
& $p -m build --wheel --no-isolation --outdir "$Root/dist" "-Cbuild-dir=$Root/build-netgen" @common '-Ccmake.define.USE_MPI=OFF' '-Ccmake.define.USE_METIS=ON' $Netgen
$wheel=(Get-ChildItem "$Root/dist/netgen_mesher_radia-*.whl").FullName
Copy-Item $wheel $Evidence
& $p -m pip install $wheel
$env:NETGEN_TEST_METIS='1'
$metis = "$Root/build-netgen/dependencies/metis"
$metisLib = Get-ChildItem -LiteralPath "$metis/lib" -Filter 'metis.lib' | Select-Object -First 1
if (!$metisLib) { throw 'Missing static METIS library' }
$cmake = "$Root/venv/Scripts/cmake.exe"
& $cmake -S "$Netgen/tests/metis" -B "$Root/metis-coexistence" -DCMAKE_BUILD_TYPE=Release "-DMETIS_INCLUDE_DIR=$metis/include" "-DMETIS_LIBRARY=$($metisLib.FullName)" "-DPython3_EXECUTABLE=$p"
& $cmake --build "$Root/metis-coexistence"
$env:PYTHONPATH="$Root/metis-coexistence;$env:PYTHONPATH"
$env:NETGEN_TEST_METIS_COEXISTENCE='1'
Push-Location "$Netgen/tests/pytest"
try {
 & $p -m pytest -q -p no:cacheprovider "--junitxml=$Evidence/netgen-pytest.xml"
 & $p -m pytest -q -s -p no:cacheprovider test_metis_partition.py | Tee-Object "$Evidence/metis-quality.log"
} finally {
 Pop-Location
}
if($NGSolve) {
 $mklVersion='2026.2.1'
 & $p -m pip install --only-binary=:all: "mkl==$mklVersion" "mkl-devel==$mklVersion"
 $env:MKL_INTERFACE_LAYER='LP64'
 $env:MKL_THREADING_LAYER='SEQUENTIAL'
 $env:NGSOLVE_BLAS_REQUIREMENT="mkl==$mklVersion"
 $mklArgs=@('-Ccmake.define.USE_MKL=ON','-Ccmake.define.MKL_LINK=sdl','-Ccmake.define.MKL_INTERFACE_LAYER=lp64','-Ccmake.define.MKL_THREADING=sequential',"-Ccmake.define.MKL_ROOT=$Root/venv/Library")
 git -C $NGSolve rev-parse HEAD | Set-Content "$Evidence/ngsolve-sha.txt"
 if((git -C $NGSolve rev-parse HEAD:external_dependencies/netgen) -ne (git -C $Netgen rev-parse HEAD)) { throw 'Netgen gitlink mismatch' }
 $config=Get-ChildItem "$Root/venv/Lib/site-packages" -Recurse -Filter NetgenConfig.cmake | Select-Object -First 1
 if(!$config) { throw 'Missing NetgenConfig.cmake' }
 $configDir=$config.DirectoryName.Replace('\','/')
 & $p -m build --wheel --no-isolation --outdir "$Root/dist" "-Cbuild-dir=$Root/build-ngsolve" @common @mklArgs '-Ccmake.define.USE_CUDA=OFF' '-Ccmake.define.USE_UMFPACK=OFF' "-Ccmake.define.NETGEN_DIR=$configDir" $NGSolve
 $wheel=(Get-ChildItem "$Root/dist/ngsolve_radia-*.whl").FullName
 Copy-Item $wheel $Evidence
 & $p -m pip install $wheel
 & $p -m pip check
 & $p -c 'import netgen, ngsolve; print(netgen.__file__, ngsolve.__file__)'
 Push-Location "$NGSolve/tests/pytest"
 try {
  & $p -m pytest -q --runslow -p no:cacheprovider "--junitxml=$Evidence/ngsolve-pytest.xml"
 } finally {
  Pop-Location
 }
}

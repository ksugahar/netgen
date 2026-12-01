$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

function Invoke-Logged([string]$Name, [string]$Executable, [string[]]$Arguments) {
    Write-Host "::group::$Name"
    try {
        & $Executable @Arguments 2>&1 | Tee-Object (Join-Path $evidence "$Name.log")
        if ($LASTEXITCODE -ne 0) {
            throw "$Name exited with code $LASTEXITCODE"
        }
    } finally {
        Write-Host '::endgroup::'
    }
}

if ($env:RUNNER_TEMP -notmatch '^[A-Za-z]:\\' -or
    [IO.DriveInfo]::new([IO.Path]::GetPathRoot($env:RUNNER_TEMP)).DriveType -ne 'Fixed') {
    throw 'RUNNER_TEMP must be on a local fixed drive'
}
$root = Join-Path $env:RUNNER_TEMP "netgen-$env:GITHUB_RUN_ID-$env:GITHUB_RUN_ATTEMPT"
$evidence = New-Item -ItemType Directory -Path "$root/evidence" -Force
$evidence = $evidence.FullName
$source = (Get-Location).Path
$upstream = '7dcb93d3a94eb488406b0966af4e9a2072fa41c8'

try {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $vs = & $vswhere -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
    if (!$vs) { throw 'Visual Studio 2022 C++ Build Tools are required' }
    $dev = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
    $compilerEnv = & cmd.exe /d /c ('call "{0}" -arch=amd64 -host_arch=amd64 -vcvars_ver=14.44 >nul && set' -f $dev)
    if ($LASTEXITCODE -ne 0) { throw 'Cannot initialize MSVC 14.44' }
    foreach ($entry in $compilerEnv) {
        if ($entry -match '^([^=]+)=(.*)$') {
            [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
        }
    }
    if ($env:VCToolsVersion -notlike '14.44.*') { throw 'MSVC 14.44 is required' }

    # Append the source encoding flag without replacing CMake's compiler defaults.
    $env:_CL_ = "$env:_CL_ /utf-8".Trim()

    $venv = "$root/venv"
    $python = "$venv/Scripts/python.exe"
    $env:PYTHONNOUSERSITE = '1'
    $env:PYTHONDONTWRITEBYTECODE = '1'
    $env:CMAKE_GENERATOR = 'Ninja'
    $env:CMAKE_BUILD_PARALLEL_LEVEL = '6'
    $env:NETGEN_ARCH = 'avx2'
    $env:OMP_NUM_THREADS = '1'
    $env:MKL_NUM_THREADS = '1'
    $env:MKL_INTERFACE_LAYER = 'LP64'
    $env:MKL_THREADING_LAYER = 'SEQUENTIAL'
    $env:CMAKE_PREFIX_PATH = $venv
    $env:TEMP = $root
    $env:TMP = $root
    if ((& git rev-parse HEAD) -ne $env:GITHUB_SHA) { throw 'Unexpected Netgen checkout SHA' }
    @("Netgen=$env:GITHUB_SHA", "NGSolve=$upstream", "MSVC=$env:VCToolsVersion") |
        Set-Content "$evidence/source.txt" -Encoding utf8
    Invoke-Logged venv py @('-3.12', '-m', 'venv', $venv)
    $env:Path = "$venv/Scripts;$venv/Library/bin;$env:Path"
    Invoke-Logged dependencies $python @('-m', 'pip', '--disable-pip-version-check', 'install',
        '--only-binary=:all:', 'build==1.3.0', 'scikit-build-core==0.11.6', 'cmake==3.31.10',
        'ninja', 'pybind11-stubgen==2.5.5', 'netgen-occt-devel==8.0.1', 'numpy', 'pytest', 'wheel', 'mkl-devel==2025.3.1')

    $ninja = "$venv/Scripts/ninja.exe".Replace([char]92, [char]47)
    $common = @("-Ccmake.define.CMAKE_MAKE_PROGRAM=$ninja", '-Ccmake.define.USE_CCACHE=OFF', '-Ccmake.define.BUILD_STUB_FILES=OFF')
    if ($env:GITHUB_REF -eq 'refs/heads/radia/v6.2.2608') { $common += '-Ccmake.define.RADIA_SPLIT_PYTHON=ON' }
    Invoke-Logged netgen-build $python (@('-m', 'build', '--wheel', '--no-isolation', '--outdir', "$root/dist",
        "-Cbuild-dir=$root/b-netgen", '-Ccmake.define.USE_GUI=OFF', '-Ccmake.define.NG_INSTALL_PYBIND=ON') + $common + @($source))
    $common = @($common | Where-Object { $_ -ne '-Ccmake.define.RADIA_SPLIT_PYTHON=ON' })
    $r19 = $env:GITHUB_REF -eq 'refs/heads/radia/v6.2.2608'
    $pattern = if ($r19) { 'netgen_mesher_radia-*.whl' } else { 'netgen_mesher-*.whl' }
    $wheels = @(Get-ChildItem "$root/dist/$pattern")
    if ($wheels.Count -ne 1) { throw 'Expected exactly one matching Netgen wheel' }
    $netgenWheel = $wheels[0].FullName
    if ($r19) {
        & $python -I -B tests/check_wheel_private_paths.py --roots-only --root $source --root $root $netgenWheel
        if ($LASTEXITCODE) { throw 'Netgen wheel path scan failed' }
        "$((Get-FileHash $netgenWheel).Hash.ToLowerInvariant())  $($wheels[0].Name)" |
            Set-Content "$evidence/wheel-sha256.txt" -Encoding utf8
    }
    Invoke-Logged netgen-install $python @('-m', 'pip', 'install', $netgenWheel)
    if ($r19) {
        & $python -I -B .github/ci/netgen-wheel-smoke.py "$evidence/wheel-smoke.json"
        if ($LASTEXITCODE) { throw 'Netgen wheel smoke failed' }
        return
    }
    $netgenCmake = Get-ChildItem "$venv/Lib/site-packages" -Recurse -Filter NetgenConfig.cmake | Select-Object -First 1
    if (!$netgenCmake) { throw 'Netgen CMake SDK is missing' }

    $ngsolve = "$root/ngsolve"
    Invoke-Logged ngsolve-clone git @('clone', '--no-checkout', 'https://github.com/NGSolve/ngsolve.git', $ngsolve)
    Invoke-Logged ngsolve-checkout git @('-C', $ngsolve, 'checkout', '--detach', $upstream)
    Invoke-Logged ngsolve-submodules git @('-C', $ngsolve, 'submodule', 'update', '--init', '--recursive')
    $mkl = (Resolve-Path "$venv/Library").Path
    $lapack = (Get-ChildItem $mkl -Recurse -Filter 'mkl_rt.lib' | Select-Object -First 1).FullName
    if (!$lapack) { throw 'Job-local oneMKL import library is missing' }
    $env:CMAKE_BUILD_PARALLEL_LEVEL = '8'
    Invoke-Logged ngsolve-build $python (@('-m', 'build', '--wheel', '--no-isolation', '--outdir', "$root/dist",
        "-Cbuild-dir=$root/b-ngsolve", '-Ccmake.define.USE_SUPERBUILD=OFF', '-Ccmake.define.USE_CUDA=OFF',
        '-Ccmake.define.USE_UMFPACK=OFF', '-Ccmake.define.USE_MKL=ON', '-Ccmake.define.MKL_INTERFACE=lp64',
        '-Ccmake.define.MKL_THREADING=sequential', "-Ccmake.define.MKL_ROOT=$mkl", '-Ccmake.define.LAPACK_ILP64=OFF',
        "-Ccmake.define.LAPACK_LIBRARIES=$lapack", "-Ccmake.define.Netgen_DIR=$($netgenCmake.DirectoryName)",
        '-Ccmake.define.NG_COMPILE_FLAGS=/arch:AVX2') + $common + @($ngsolve))
    $ngsolveWheel = (Get-ChildItem "$root/dist/ngsolve-*.whl").FullName
    Invoke-Logged ngsolve-install $python @('-m', 'pip', 'install', '--no-deps', $ngsolveWheel)
    Get-FileHash $netgenWheel, $ngsolveWheel | ForEach-Object {
        "$($_.Hash.ToLowerInvariant())  $([IO.Path]::GetFileName($_.Path))"
    } | Set-Content "$evidence/wheel-sha256.txt" -Encoding utf8
    $pythonHome = & $python -c 'import sys; print(sys.base_prefix)'
    $site = "$venv/Lib/site-packages"
    $env:Path = "$venv/bin;$pythonHome;$site/netgen;$site/netgen/lib;$site/netgen_mesher.libs;$site/ngsolve;$env:Path"
    Invoke-Logged import $python @('-c', 'import netgen, ngsolve; print(netgen.__file__, ngsolve.__file__)')
    Invoke-Logged pytest $python @('-m', 'pytest', '-q', '-p', 'no:cacheprovider', "--basetemp=$root/pytest",
        "--junitxml=$evidence/pytest.xml", 'tests/pytest/test_curved_prism.py', 'tests/pytest/test_curved_pyramid.py')
    [xml]$junit = Get-Content "$evidence/pytest.xml"
    if ([int]$junit.testsuites.testsuite.skipped -ne 0) { throw 'A required regression was skipped' }

    $env:_CL_ = "$env:_CL_ /arch:AVX2"
    $plugin = "$root/b-plugin"
    $cubit = Join-Path $env:ProgramFiles 'Coreform Cubit 2026.8'
    Invoke-Logged plugin-configure cmake @('-S', 'plugins/cubit-to-netgen', '-B', $plugin, '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release', '-DCUBIT_TO_NETGEN=ON', '-DNETGEN_CURVING_PYMODULE=ON',
        "-DNetgen_DIR=$($netgenCmake.DirectoryName)", "-DCubit_DIR=$cubit/cmake",
        "-DPython3_EXECUTABLE=$python")
    Invoke-Logged plugin-build cmake @('--build', $plugin, '--parallel', '6')
    Invoke-Logged native-tests ctest @('--test-dir', $plugin, '--output-on-failure', '--no-tests=error',
        '--output-junit', "$evidence/native.xml")
    $repro = 'tests/pytest/refit_repro'
    Invoke-Logged tet-refit $python @("$repro/refit-sphere.py", '--extension', $plugin, '--scratch', "$root/refit",
        '--report', "$evidence/tet-refit.json")
    Invoke-Logged mixed-refit $python @("$repro/refit-mixed-sphere-rebound.py", $plugin, "$root/refit",
        "$evidence/mixed-refit.json")
    $env:Path = "$cubit/bin;$env:Path"
    # Cubit license diagnostics can include machine and account details.
    # The public artifact carries only the conversion report and exit status.
    & $python '.github/ci/cubit-cylinder.py' $cubit $plugin $root "$evidence/cylinder.json" *> "$root/cubit-private.log"
    $cubitExit = $LASTEXITCODE
    "Cubit batch conversion exit code: $cubitExit" | Tee-Object "$evidence/cubit.log"
    if ($cubitExit -ne 0) { throw "Cubit batch conversion failed with code $cubitExit" }
    $packageWork = New-Item -ItemType Directory -Path "$root/packaging"
    Invoke-Logged package-wheels $python @('.github/ci/package-wheels.py', $netgenWheel,
        $ngsolveWheel, $plugin, $packageWork.FullName, $evidence, $env:GITHUB_SHA)
} finally {
    Get-ChildItem -File $evidence | Where-Object Name -ne 'SHA256SUMS' | Sort-Object Name | ForEach-Object {
        "$((Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant())  $($_.Name)"
    } | Set-Content "$evidence/SHA256SUMS" -Encoding utf8
}

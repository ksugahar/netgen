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
    Invoke-Logged netgen-build $python (@('-m', 'build', '--wheel', '--no-isolation', '--outdir', "$root/dist",
        "-Cbuild-dir=$root/b-netgen", '-Ccmake.define.USE_GUI=OFF', '-Ccmake.define.NG_INSTALL_PYBIND=ON') + $common + @($source))
    $wheels = @(Get-ChildItem "$root/dist/netgen_mesher_radia-*.whl")
    if ($wheels.Count -ne 1) { throw 'Expected exactly one matching Netgen wheel' }
    $netgenWheel = $wheels[0].FullName
    & $python -I -B tests/check_wheel_private_paths.py --roots-only --root $source --root $root $netgenWheel
    if ($LASTEXITCODE) { throw 'Netgen wheel path scan failed' }
    "$((Get-FileHash $netgenWheel).Hash.ToLowerInvariant())  $($wheels[0].Name)" |
        Set-Content "$evidence/wheel-sha256.txt" -Encoding utf8
    Invoke-Logged netgen-install $python @('-m', 'pip', 'install', $netgenWheel)
    Invoke-Logged wheel-smoke $python @('-I', '-B', '.github/ci/netgen-wheel-smoke.py', "$evidence/wheel-smoke.json")
    Invoke-Logged curved-prism $python @('-I', '-B', '-m', 'pytest', '-q', 'tests/pytest/test_curved_prism.py')
} finally {
    Set-Location $source
}

[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',
    [ValidateSet('x86', 'x64', 'arm64')]
    [string]$Architecture,
    [string]$Generator,
    [switch]$BuildManualTests
)

$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot

function Get-HostArchitecture {
    $architecture = $env:PROCESSOR_ARCHITEW6432
    if (-not $architecture) { $architecture = $env:PROCESSOR_ARCHITECTURE }
    if (-not $architecture) {
        $architecture = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    }
    switch -Regex ($architecture.ToLowerInvariant()) {
        '^(arm64|aarch64)$' { return 'arm64' }
        '^(amd64|x64|x86_64)$' { return 'x64' }
        '^(x86|i[3-6]86)$' { return 'x86' }
        default { throw "Unsupported host architecture: $architecture" }
    }
}

if (-not $Architecture) { $Architecture = Get-HostArchitecture }
$Architecture = $Architecture.ToLowerInvariant()
$hostArchitecture = Get-HostArchitecture
$isWindowsHost = $env:OS -eq 'Windows_NT'
if (-not $isWindowsHost) { throw 'windows-speech-synthesis requires Windows.' }
if (-not $Generator) { $Generator = 'Visual Studio 17 2022' }

$generatorArguments = @('-G', $Generator)
if ($Generator -like 'Visual Studio*') {
    $visualStudioArchitecture = switch ($Architecture) {
        'x86' { 'Win32' }
        'x64' { 'x64' }
        'arm64' { 'ARM64' }
    }
    $generatorArguments += @('-A', $visualStudioArchitecture)
} elseif ($Architecture -ne $hostArchitecture) {
    throw "Generator '$Generator' cannot target $Architecture from a $hostArchitecture host."
}

$buildFolder = "$Configuration-$Architecture"
$buildDirectory = Join-Path $projectRoot (Join-Path '.builds' $buildFolder)
$installDirectory = Join-Path (Join-Path $projectRoot '.dist') $buildFolder
$logDirectory = Join-Path $projectRoot '.logs'
$timestamp = Get-Date -Format 'yyyy-MM-dd_HH-mm-ss'
$logPath = Join-Path $logDirectory "${timestamp}_${Configuration}_${Architecture}_build.log"
$collisionNumber = 1
while (Test-Path -LiteralPath $logPath) {
    $logPath = Join-Path $logDirectory (
        '{0}_build_{1}_{2:D2}.log' -f $timestamp, $Configuration, $collisionNumber
    )
    $collisionNumber++
}
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
New-Item -ItemType Directory -Force -Path @($buildDirectory, $installDirectory, $logDirectory) | Out-Null
[System.IO.File]::WriteAllText($logPath, '', $utf8NoBom)

function Write-BuildLog {
    param([string]$Message, [string]$Level = 'INFO ', [string]$Stage = $script:BuildStage)
    $line = '[' + [DateTimeOffset]::Now.ToString('yyyy-MM-dd') + '] [' +
        [DateTimeOffset]::Now.ToString('HH:mm:ss.fffzzz') + "] [$Level] [$Stage] $Message"
    Write-Host $Message
    [System.IO.File]::AppendAllText($logPath, $line + [Environment]::NewLine, $utf8NoBom)
}

function Repair-StaleCMakeCache {
    param([string[]]$Arguments, [string]$Stage)
    $buildPath = $null
    $sourcePath = $PSScriptRoot
    $requestedGenerator = $null
    $requestedPlatform = $null
    for ($index = 0; $index -lt ($Arguments.Count - 1); $index++) {
        if ($Arguments[$index] -ieq '-B') { $buildPath = $Arguments[$index + 1] }
        elseif ($Arguments[$index] -ieq '-S') { $sourcePath = $Arguments[$index + 1] }
        elseif ($Arguments[$index] -ieq '-G') { $requestedGenerator = $Arguments[$index + 1] }
        elseif ($Arguments[$index] -ieq '-A') { $requestedPlatform = $Arguments[$index + 1] }
    }
    if (-not $buildPath) { return }
    $buildPath = [System.IO.Path]::GetFullPath($buildPath).TrimEnd([char[]]@('\', '/'))
    $sourcePath = [System.IO.Path]::GetFullPath($sourcePath).TrimEnd([char[]]@('\', '/'))
    $projectPath = [System.IO.Path]::GetFullPath($PSScriptRoot).TrimEnd([char[]]@('\', '/'))
    $cachePath = Join-Path $buildPath 'CMakeCache.txt'
    if (-not (Test-Path -LiteralPath $cachePath -PathType Leaf)) { return }
    if (-not $buildPath.StartsWith($projectPath + [System.IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to repair CMake cache outside the project: $buildPath"
    }
    $cache = Get-Content -LiteralPath $cachePath
    $getCacheValue = {
        param([string]$Name)
        $entry = $cache | Where-Object { $_ -match "^${Name}:.*=" } | Select-Object -First 1
        if ($entry) { return ($entry -split '=', 2)[1] }
        return ''
    }
    $cachedSource = & $getCacheValue 'CMAKE_HOME_DIRECTORY'
    $cachedBuild = & $getCacheValue 'CMAKE_CACHEFILE_DIR'
    $cachedGenerator = & $getCacheValue 'CMAKE_GENERATOR'
    $cachedPlatform = & $getCacheValue 'CMAKE_GENERATOR_PLATFORM'
    $mismatch = $false
    if ($cachedSource) { $mismatch = $mismatch -or -not [string]::Equals([System.IO.Path]::GetFullPath($cachedSource), $sourcePath, [StringComparison]::OrdinalIgnoreCase) }
    if ($cachedBuild) { $mismatch = $mismatch -or -not [string]::Equals([System.IO.Path]::GetFullPath($cachedBuild), $buildPath, [StringComparison]::OrdinalIgnoreCase) }
    if ($requestedGenerator) { $mismatch = $mismatch -or -not [string]::Equals($cachedGenerator, $requestedGenerator, [StringComparison]::OrdinalIgnoreCase) }
    if ($requestedPlatform) { $mismatch = $mismatch -or -not [string]::Equals($cachedPlatform, $requestedPlatform, [StringComparison]::OrdinalIgnoreCase) }
    if ($mismatch) {
        Write-BuildLog -Message "Stale CMake cache detected; recreating generated build directory '$buildPath'. " -Level 'WARN ' -Stage $Stage
        Remove-Item -LiteralPath $buildPath -Recurse -Force
    }
}

function Invoke-LoggedCommand {
    param([string]$FilePath, [string[]]$Arguments, [string]$Stage)
    $script:BuildStage = $Stage
    if ([System.IO.Path]::GetFileNameWithoutExtension($FilePath) -ieq 'cmake' -and $Arguments -contains '-B') {
        Repair-StaleCMakeCache -Arguments $Arguments -Stage $Stage
    }
    Write-BuildLog -Message ('> {0} {1}' -f $FilePath, ($Arguments -join ' ')) -Stage $Stage
    $previousPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $FilePath @Arguments 2>&1 | ForEach-Object {
            $line = if ($_ -is [System.Management.Automation.ErrorRecord]) { $_.Exception.Message } else { [string]$_ }
            $level = 'INFO '
            if ($line -match '(?i)(CMake Error|fatal error|error [A-Z]+\d+)') { $level = 'ERROR' }
            elseif ($line -match '(?i)(CMake Warning|warning [A-Z]+\d+)') { $level = 'WARN ' }
            Write-BuildLog -Message $line -Level $level -Stage $Stage
        }
        $exitCode = $LASTEXITCODE
    } finally { $ErrorActionPreference = $previousPreference }
    if ($exitCode -ne 0) { throw "$FilePath exited with code $exitCode." }
    Write-BuildLog -Message 'Command completed successfully [exit=0]' -Level 'SUCCESS' -Stage $Stage
}

$script:BuildStage = 'build'
try {
    Write-BuildLog -Message "windows-speech-synthesis build started; configuration=$Configuration; architecture=$Architecture; log=$logPath" -Level 'START'
    $configureArguments = $generatorArguments + @(
        '-S', $projectRoot,
        '-B', $buildDirectory,
        "-DCMAKE_INSTALL_PREFIX=$installDirectory",
        "-DWINDOWS_SPEECH_ARCHITECTURE=$Architecture",
        '-DWINDOWS_SPEECH_BUILD_EXAMPLES=ON',
        '-DWINDOWS_SPEECH_BUILD_TESTS=ON',
        "-DWINDOWS_SPEECH_BUILD_MANUAL_TESTS=$(if ($BuildManualTests) { 'ON' } else { 'OFF' })"
    )
    if ($Generator -notlike 'Visual Studio*' -and $Generator -notlike '*Multi-Config*') {
        $configureArguments += "-DCMAKE_BUILD_TYPE=$Configuration"
    }
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments $configureArguments -Stage 'cmake'
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments @('--build', $buildDirectory, '--config', $Configuration, '--parallel') -Stage 'compile'

    $canRunTests = $true
    if ($hostArchitecture -eq 'x64') { $canRunTests = $Architecture -in @('x86', 'x64') }
    elseif ($hostArchitecture -eq 'x86') { $canRunTests = $Architecture -eq 'x86' }
    elseif ($hostArchitecture -eq 'arm64') { $canRunTests = $Architecture -in @('x86', 'x64', 'arm64') }

    if ($canRunTests) {
        Invoke-LoggedCommand -FilePath 'ctest' -Arguments @('--test-dir', $buildDirectory, '-C', $Configuration, '--output-on-failure') -Stage 'test'
    } else {
        Write-BuildLog -Message "Skipping test execution: $Architecture binaries cannot run on the $hostArchitecture host." -Level 'WARN ' -Stage 'test'
    }

    Invoke-LoggedCommand -FilePath 'cmake' -Arguments @('--install', $buildDirectory, '--config', $Configuration, '--prefix', $installDirectory) -Stage 'install'

    $consumerSource = Join-Path $projectRoot 'tests\package-consumer'
    $consumerBuild = Join-Path $buildDirectory 'package-consumer'
    $consumerConfigure = $generatorArguments + @('-S', $consumerSource, '-B', $consumerBuild, "-DCMAKE_PREFIX_PATH=$installDirectory")
    if ($Generator -notlike 'Visual Studio*' -and $Generator -notlike '*Multi-Config*') {
        $consumerConfigure += "-DCMAKE_BUILD_TYPE=$Configuration"
    }
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments $consumerConfigure -Stage 'package-test'
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments @('--build', $consumerBuild, '--config', $Configuration, '--parallel') -Stage 'package-test'
    if ($canRunTests) {
        Invoke-LoggedCommand -FilePath 'ctest' -Arguments @('--test-dir', $consumerBuild, '-C', $Configuration, '--output-on-failure') -Stage 'package-test'
    }

    Invoke-LoggedCommand -FilePath 'cpack' -Arguments @('--config', (Join-Path $buildDirectory 'CPackConfig.cmake'), '-C', $Configuration, '-B', $installDirectory) -Stage 'package'
    $packageStage = Join-Path $installDirectory '_CPack_Packages'
    if (Test-Path -LiteralPath $packageStage -PathType Container) {
        Remove-Item -LiteralPath $packageStage -Recurse -Force
    }
    Write-BuildLog -Message 'Build, tests, example compilation, installation, and packaging completed successfully.' -Level 'SUCCESS'
    exit 0
} catch {
    Write-BuildLog -Message $_.Exception.Message -Level 'ERROR'
    Write-BuildLog -Message 'Build finished with failure [exit=1]' -Level 'FAILED'
    exit 1
}

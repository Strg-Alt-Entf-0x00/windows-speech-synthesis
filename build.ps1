[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',
    [string]$Generator
)

$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$normalizedProjectRoot = (Get-Item -LiteralPath $projectRoot).FullName.ToLowerInvariant()
$pathHashAlgorithm = [System.Security.Cryptography.SHA256]::Create()
try {
    $pathHashBytes = [System.Text.Encoding]::UTF8.GetBytes($normalizedProjectRoot)
    $checkoutId = [System.BitConverter]::ToString(
        $pathHashAlgorithm.ComputeHash($pathHashBytes)
    ).Replace('-', '').Substring(0, 8).ToLowerInvariant()
}
finally {
    $pathHashAlgorithm.Dispose()
}
$buildDirectory = Join-Path $projectRoot (
    '.builds\{0}-{1}' -f $Configuration.ToLowerInvariant(), $checkoutId
)
$installDirectory = Join-Path $projectRoot '.dist\install'
$logDirectory = Join-Path $projectRoot '.logs'
if ($Configuration -eq 'Debug') {
    $installDirectory = Join-Path $installDirectory 'debug'
}

New-Item -ItemType Directory -Force -Path $logDirectory | Out-Null
$started = [DateTimeOffset]::Now
$timestamp = Get-Date -Format 'yyyy-MM-dd_HH-mm-ss'
$profile = $Configuration.ToUpperInvariant()
$logPath = Join-Path $logDirectory "${timestamp}_build_${profile}.log"
$collisionNumber = 1
while (Test-Path -LiteralPath $logPath) {
    $logPath = Join-Path $logDirectory (
        '{0}_build_{1}_{2:D2}.log' -f $timestamp, $profile, $collisionNumber
    )
    $collisionNumber++
}
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$script:BuildStage = 'build'
$script:LogWriter = New-Object System.IO.StreamWriter($logPath, $false, $utf8NoBom)
$script:LogWriter.AutoFlush = $true

function Write-BuildLog {
    param(
        [string]$Message,
        [string]$Level = 'INFO ',
        [string]$Stage = $script:BuildStage
    )

    $now = [DateTimeOffset]::Now
    $timestampText = '[' + $now.ToString('yyyy-MM-ddTHH:mm:ss.fffzzz') + ']'
    $script:LogWriter.WriteLine("$timestampText [$Level] [$Stage] $Message")
    Write-Host $Message
}

function Invoke-LoggedCommand {
    param(
        [Parameter(Mandatory)][string]$FilePath,
        [Parameter(Mandatory)][string[]]$Arguments,
        [Parameter(Mandatory)][string]$Stage
    )

    Write-BuildLog -Message ($FilePath + ' ' + ($Arguments -join ' ')) -Stage $Stage
    $previousPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $FilePath @Arguments 2>&1 | ForEach-Object {
            $line = [string]$_
            $level = 'INFO '
            if ($line -match '(?i)(CMake Error|fatal error|errors while running CTest|error [A-Z]+\d+)') {
                $level = 'ERROR'
            }
            elseif ($line -match '(?i)(CMake Warning|warning [A-Z]+\d+)') {
                $level = 'WARN '
            }
            Write-BuildLog -Message $line -Level $level -Stage $Stage
        }
        $commandExitCode = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $previousPreference
    }
    if ($commandExitCode -ne 0) {
        throw "$FilePath failed with exit code $commandExitCode."
    }
}

$configureArguments = @()
if ($Generator) {
    $configureArguments += @('-G', $Generator)
}
$configureArguments += @(
    '-S', $projectRoot,
    '-B', $buildDirectory,
    "-DCMAKE_INSTALL_PREFIX=$installDirectory",
    '-DWINDOWS_SPEECH_BUILD_EXAMPLES=ON',
    '-DWINDOWS_SPEECH_BUILD_TESTS=ON'
)

Write-BuildLog -Message "Windows speech synthesis build; UTF-8; profile=$Configuration; log=$logPath" -Stage 'build'
Write-BuildLog -Message 'Build started' -Level 'START' -Stage 'build'
try {
    $script:BuildStage = 'cmake'
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments $configureArguments -Stage 'cmake'

    $script:BuildStage = 'compile'
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments @(
        '--build', $buildDirectory,
        '--config', $Configuration,
        '--parallel'
    ) -Stage 'compile'

    $script:BuildStage = 'test'
    Invoke-LoggedCommand -FilePath 'ctest' -Arguments @(
        '--test-dir', $buildDirectory,
        '-C', $Configuration,
        '--output-on-failure'
    ) -Stage 'test'

    $script:BuildStage = 'install'
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments @(
        '--install', $buildDirectory,
        '--config', $Configuration,
        '--prefix', $installDirectory
    ) -Stage 'install'

    $packageBuildDirectory = Join-Path $projectRoot (
        '.builds\package-consumer-{0}-{1}' -f $Configuration.ToLowerInvariant(), $checkoutId
    )
    $consumerConfigureArguments = @()
    if ($Generator) {
        $consumerConfigureArguments += @('-G', $Generator)
    }
    $consumerConfigureArguments += @(
        '-U', 'windows_speech_synthesis_DIR',
        '-S', (Join-Path $projectRoot 'tests\package_consumer'),
        '-B', $packageBuildDirectory,
        "-DCMAKE_PREFIX_PATH=$installDirectory"
    )
    $script:BuildStage = 'package-test'
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments $consumerConfigureArguments -Stage 'package-test'
    Invoke-LoggedCommand -FilePath 'cmake' -Arguments @(
        '--build', $packageBuildDirectory,
        '--config', $Configuration,
        '--parallel'
    ) -Stage 'package-test'
    Invoke-LoggedCommand -FilePath 'ctest' -Arguments @(
        '--test-dir', $packageBuildDirectory,
        '-C', $Configuration,
        '--output-on-failure'
    ) -Stage 'package-test'

    $duration = [DateTimeOffset]::Now - $started
    Write-BuildLog -Message ('Build, tests, package consumer, and installation completed successfully; duration={0:hh\:mm\:ss\.fff}' -f $duration) -Level 'SUCCESS' -Stage 'build'
    Write-BuildLog -Message 'Build finished successfully [exit=0]' -Level 'SUCCESS' -Stage 'build'
}
catch {
    Write-BuildLog -Message $_.Exception.Message -Level 'ERROR' -Stage $script:BuildStage
    $duration = [DateTimeOffset]::Now - $started
    Write-BuildLog -Message ('Build finished with failure [exit=1; duration={0:hh\:mm\:ss\.fff}]' -f $duration) -Level 'FAILED' -Stage 'build'
    throw
}
finally {
    $script:LogWriter.Dispose()
    Write-Host "Build log saved to: $logPath"
}

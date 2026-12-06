<#
  Finds the JDK and Android SDK for every script in this project, so none of them hard-codes a path.

  Dot-source it:  . .\scripts\toolchain.ps1        (from android\)

  It sets $JavaHome, $AndroidSdk, $Adb and $Emulator, and exports JAVA_HOME / ANDROID_HOME /
  ANDROID_SDK_ROOT / PATH so gradlew.bat, adb and avdmanager all use the same toolchain.

  Each location is a list of candidates and the first hit wins. An explicit environment variable always
  beats a guess. Wildcards allow for a JDK patch-level bump; the newest matching folder wins.

  PowerShell 5.1: no '&&', no ternary, no '??'.
#>

function Resolve-FirstPath {
    param([string[]]$Candidates, [string]$Probe)
    foreach ($c in $Candidates) {
        if (-not $c) { continue }
        $hits = @(Get-Item -Path $c -ErrorAction SilentlyContinue | Sort-Object Name -Descending)
        foreach ($h in $hits) {
            if (Test-Path (Join-Path $h.FullName $Probe)) { return $h.FullName }
        }
    }
    return $null
}

# JDK 17 is what AGP 8.x is built and tested against. Android Studio's bundled JBR also works and is the
# last resort, because a machine with Studio always has it.
$JavaHome = Resolve-FirstPath -Probe 'bin\java.exe' -Candidates @(
    $env:FLUXDM_JAVA_HOME,
    $env:JAVA_HOME,
    'C:\dev-tools\jdk\jdk-17*',
    'D:\dev-tools\jdk\jdk-17*',
    'C:\Program Files\Android\Android Studio\jbr'
)

$AndroidSdk = Resolve-FirstPath -Probe 'platform-tools\adb.exe' -Candidates @(
    $env:ANDROID_HOME,
    $env:ANDROID_SDK_ROOT,
    (Join-Path $env:LOCALAPPDATA 'Android\Sdk'),
    'C:\dev-tools\android-sdk',
    'D:\dev-tools\android-sdk'
)

if (-not $JavaHome)   { throw 'No JDK found. Set FLUXDM_JAVA_HOME or JAVA_HOME to a JDK 17 install.' }
if (-not $AndroidSdk) { throw 'No Android SDK found. Set ANDROID_HOME to the SDK root.' }

$Adb      = Join-Path $AndroidSdk 'platform-tools\adb.exe'
$Emulator = Join-Path $AndroidSdk 'emulator\emulator.exe'

$env:JAVA_HOME        = $JavaHome
$env:ANDROID_HOME     = $AndroidSdk
$env:ANDROID_SDK_ROOT = $AndroidSdk
if ($env:PATH -notlike "*$JavaHome\bin*") {
    $env:PATH = "$JavaHome\bin;$AndroidSdk\platform-tools;$env:PATH"
}

$ErrorActionPreference = "Stop"

# ============================================================
# CDP dependency setup
# ============================================================
#
# Downloads the NASA/JPL CSPICE toolkit and the two SPICE kernel
# files CDP needs, and checks every download against a pinned
# SHA-256 hash.
#
# Why pin? The celestial seed is computed from planet distances.
# A different CSPICE version or kernel file can change those
# distances slightly, which can change seeds. Pinning makes
# every machine use exactly the same inputs.
#
# If NAIF publishes a new version of a file, the hash check fails
# on purpose. Updating a pin is a deliberate change: update the
# hash below, rerun the tests and the Phase 2 experiments, and
# record it in docs/TECHNICAL_NOTES.md.
# ============================================================

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$TempRoot = Join-Path $env:TEMP ("cdp-spice-" + [guid]::NewGuid().ToString())

# Pinned versions
$CspiceVersion = "N0067"

$ToolkitUrl    = "https://naif.jpl.nasa.gov/pub/naif/toolkit/C/PC_Windows_VisualC_64bit/packages/cspice.zip"
$ToolkitSha256 = "98d60b814b412fa55294aeaaeb7dab46d849cc87a8b709ffe835d08de17625dc"

$LskUrl        = "https://naif.jpl.nasa.gov/pub/naif/generic_kernels/lsk/naif0012.tls"
$LskSha256     = "678e32bdb5a744117a467cd9601cd6b373f0e9bc9bbde1371d5eee39600a039b"

$SpkUrl        = "https://naif.jpl.nasa.gov/pub/naif/generic_kernels/spk/planets/de440.bsp"
$SpkSha256     = "a4ce9bf9b3282becc9f4b2ac3cebe03a2ae7599981aabd7265fd8482fff7c4b5"

$CspiceDir  = Join-Path $Root "cspice"
$KernelsDir = Join-Path $Root "kernels"

function Download-File {
    param(
        [Parameter(Mandatory=$true)][string]$Url,
        [Parameter(Mandatory=$true)][string]$Destination
    )

    Write-Host "Downloading: $Url"

    $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
    if ($curl) {
        & curl.exe -L --fail --retry 3 --output $Destination $Url
        if ($LASTEXITCODE -ne 0) {
            throw "Download failed: $Url"
        }
    }
    else {
        Invoke-WebRequest -Uri $Url -OutFile $Destination -UseBasicParsing
    }
}

# Throws if the file's SHA-256 is not the pinned value.
# When -DeleteOnMismatch is given, a bad download is removed.
function Assert-Sha256 {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][string]$Expected,
        [switch]$DeleteOnMismatch
    )

    $actual = (Get-FileHash -Path $Path -Algorithm SHA256).Hash.ToLowerInvariant()

    if ($actual -ne $Expected) {
        if ($DeleteOnMismatch) {
            Remove-Item -Path $Path -Force -ErrorAction SilentlyContinue
        }

        throw ("SHA-256 mismatch for $(Split-Path -Leaf $Path).`n" +
               "  expected: $Expected`n" +
               "  actual:   $actual`n" +
               "The file is not the pinned version. If NAIF has published a new version, " +
               "updating the pin is a deliberate change (see the comment at the top of this script). " +
               "If an existing local file is damaged, delete it and run this script again.")
    }

    Write-Host "  SHA-256 OK: $(Split-Path -Leaf $Path)"
}

# Downloads a kernel if it is missing, then checks its hash
# (existing files are checked too).
function Get-Kernel {
    param(
        [Parameter(Mandatory=$true)][string]$Url,
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][string]$Sha256
    )

    if (Test-Path $Path) {
        Write-Host "$(Split-Path -Leaf $Path) already exists. Checking it."
        Assert-Sha256 -Path $Path -Expected $Sha256
    }
    else {
        Download-File -Url $Url -Destination $Path
        Assert-Sha256 -Path $Path -Expected $Sha256 -DeleteOnMismatch
    }
}

try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    New-Item -ItemType Directory -Path $TempRoot -Force | Out-Null
    New-Item -ItemType Directory -Path $KernelsDir -Force | Out-Null

    $NeedToolkit = -not (
        (Test-Path (Join-Path $CspiceDir "include\SpiceUsr.h")) -and
        (Test-Path (Join-Path $CspiceDir "lib\cspice.lib")) -and
        (Test-Path (Join-Path $CspiceDir "lib\csupport.lib"))
    )

    if ($NeedToolkit) {
        $ToolkitZip = Join-Path $TempRoot "cspice.zip"
        Download-File -Url $ToolkitUrl -Destination $ToolkitZip
        Assert-Sha256 -Path $ToolkitZip -Expected $ToolkitSha256 -DeleteOnMismatch

        Write-Host "Extracting CSPICE..."
        Expand-Archive -Path $ToolkitZip -DestinationPath $TempRoot -Force

        $ExtractedCspice = Join-Path $TempRoot "cspice"
        if (-not (Test-Path $ExtractedCspice)) {
            $Candidate = Get-ChildItem -Path $TempRoot -Directory -Recurse |
                Where-Object { $_.Name -eq "cspice" } |
                Select-Object -First 1

            if ($null -eq $Candidate) {
                throw "Could not find the cspice folder after extracting the toolkit."
            }

            $ExtractedCspice = $Candidate.FullName
        }

        if (Test-Path $CspiceDir) {
            Remove-Item -Path $CspiceDir -Recurse -Force
        }

        Copy-Item -Path $ExtractedCspice -Destination $CspiceDir -Recurse -Force
    }
    else {
        Write-Host "CSPICE is already installed in this repository. Skipping toolkit download."
    }

    # The CSPICE package contains a marker file named after its version.
    if (-not (Test-Path (Join-Path $CspiceDir $CspiceVersion))) {
        throw ("The CSPICE in $CspiceDir is not version $CspiceVersion. " +
               "Delete the cspice folder and run this script again.")
    }
    Write-Host "  CSPICE version: $CspiceVersion"

    $LskPath = Join-Path $KernelsDir "naif0012.tls"
    Get-Kernel -Url $LskUrl -Path $LskPath -Sha256 $LskSha256

    $SpkPath = Join-Path $KernelsDir "de440.bsp"
    if (-not (Test-Path $SpkPath)) {
        Write-Host "DE440 is about 114 MB, so this download may take a little while."
    }
    Get-Kernel -Url $SpkUrl -Path $SpkPath -Sha256 $SpkSha256

    $RequiredFiles = @(
        (Join-Path $CspiceDir "include\SpiceUsr.h"),
        (Join-Path $CspiceDir "lib\cspice.lib"),
        (Join-Path $CspiceDir "lib\csupport.lib"),
        $LskPath,
        $SpkPath
    )

    foreach ($File in $RequiredFiles) {
        if (-not (Test-Path $File)) {
            throw "Setup did not create required file: $File"
        }
    }

    Write-Host ""
    Write-Host "Setup complete (CSPICE $CspiceVersion, naif0012.tls, de440.bsp; all hashes verified)." -ForegroundColor Green
    Write-Host "Open CDP-Experiment.slnx in Visual Studio, select x64, then build/run."
}
catch {
    Write-Host ""
    Write-Host "Dependency setup failed:" -ForegroundColor Red
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 1
}
finally {
    if (Test-Path $TempRoot) {
        Remove-Item -Path $TempRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

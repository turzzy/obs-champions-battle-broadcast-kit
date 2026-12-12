[CmdletBinding()]
param(
    [ValidateSet('x64')]
    [string] $Target = 'x64',
    [ValidateSet('Debug', 'RelWithDebInfo', 'Release', 'MinSizeRel')]
    [string] $Configuration = 'RelWithDebInfo',
    [ValidateSet('Both', 'Zip', 'Installer')]
    [string] $Format = 'Both'
)

$ErrorActionPreference = 'Stop'

if ( $DebugPreference -eq 'Continue' ) {
    $VerbosePreference = 'Continue'
    $InformationPreference = 'Continue'
}

if ( $Format -ne 'Zip' -and (!$IsWindows -or ![System.Environment]::Is64BitOperatingSystem) ) {
    throw "Building the installer requires 64-bit Windows with Inno Setup 6.3 or newer."
}

if ( $PSVersionTable.PSVersion -lt '7.2.0' ) {
    Write-Warning 'The packaging script requires PowerShell Core 7. Install or upgrade your PowerShell version: https://aka.ms/pscore6'
    exit 2
}

function Package {
    trap {
        Write-Error $_
        exit 2
    }

    $ProjectRoot = Resolve-Path -Path "$PSScriptRoot/../.."
    $BuildSpecFile = "${ProjectRoot}/buildspec.json"

    $UtilityFunctions = Get-ChildItem -Path $PSScriptRoot/utils.pwsh/*.ps1 -Recurse

    foreach( $Utility in $UtilityFunctions ) {
        Write-Debug "Loading $($Utility.FullName)"
        . $Utility.FullName
    }

    $BuildSpec = Get-Content -Path ${BuildSpecFile} -Raw | ConvertFrom-Json
    $ProductName = $BuildSpec.name
    $ProductVersion = $BuildSpec.version

    $OutputName = "${ProductName}-${ProductVersion}-windows-${Target}"
    $ReleaseDir = Join-Path $ProjectRoot 'release'
    $StageDir = Join-Path $ReleaseDir $Configuration
    $StagedPlugin = Join-Path $StageDir $ProductName
    $Dll = "${ProductName}.dll"
    $RequiredFiles = @(
        "bin/64bit/$Dll", 'data/manifest.json', 'data/LICENSE', 'data/THIRD-PARTY-NOTICES.md',
        'data/covers/full.mp4', 'data/covers/moves.mp4', 'data/effects/pbk-mosaic.effect',
        'data/backgrounds/personal.png', 'data/backgrounds/tournament.png',
        'data/locale/en-US.tsv', 'data/locale/en-US.ini', 'data/locale/ja-JP.ini'
    )
    foreach ($File in $RequiredFiles) {
        if (!(Test-Path -LiteralPath (Join-Path $StagedPlugin $File) -PathType Leaf)) {
            throw "'${File}' is missing from '${StagedPlugin}'. Run CMake install into '${StageDir}' first."
        }
    }

    if ($Format -ne 'Installer') {
        Log-Group "Building and checking the Windows ZIP..."
        # Stage only runtime files, excluding PDBs and unrelated CMake outputs.
        $Temp = Join-Path $ReleaseDir ([guid]::NewGuid().ToString('N'))
        $Folder = Join-Path $Temp $ProductName
        $Archive = Join-Path $Temp "$OutputName.zip"
        try {
            New-Item -ItemType Directory -Path "$Folder/bin/64bit" -Force | Out-Null
            $SourceDll = Join-Path $StagedPlugin "bin/64bit/$Dll"
            # OBS 33+ uses the root. OBS 31/32 use bin/64bit.
            Copy-Item -LiteralPath $SourceDll -Destination $Folder
            Copy-Item -LiteralPath $SourceDll -Destination "$Folder/bin/64bit"
            Copy-Item -LiteralPath "$StagedPlugin/data" -Destination $Folder -Recurse
            Compress-Archive -LiteralPath $Folder -DestinationPath $Archive -CompressionLevel Optimal
            Expand-Archive -LiteralPath $Archive -DestinationPath "$Temp/check"
            foreach ($File in ($RequiredFiles + $Dll)) {
                $Original = if ($File -eq $Dll) { $SourceDll } else { Join-Path $StagedPlugin $File }
                $Extracted = Join-Path "$Temp/check/$ProductName" $File
                if ((Get-FileHash -LiteralPath $Extracted).Hash -ne (Get-FileHash -LiteralPath $Original).Hash) {
                    throw "ZIP verification failed for $File"
                }
            }
            Move-Item -LiteralPath $Archive -Destination "$ReleaseDir/$OutputName.zip" -Force
        } finally {
            if (Test-Path -LiteralPath $Temp) { Remove-Item -LiteralPath $Temp -Recurse -Force }
        }
        Log-Group
        if ($Format -eq 'Zip') { return }
    }

    $Compiler = Get-Command -Name ISCC.exe -CommandType Application -ErrorAction SilentlyContinue |
        Select-Object -First 1 -ExpandProperty Source
    if (!$Compiler) {
        $Compiler = Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6/ISCC.exe'
        if (!(Test-Path -LiteralPath $Compiler -PathType Leaf)) {
            throw 'Inno Setup 6.3 or newer is required. Install it or add ISCC.exe to PATH.'
        }
    }

    Log-Group "Building ${ProductName} installer..."
    $CompilerArgs = @(
        "/O${ReleaseDir}"
        "/F${OutputName}-setup"
        "/DPluginId=${ProductName}"
        "/DProductName=$($BuildSpec.displayName)"
        "/DProductVersion=${ProductVersion}"
        "/DPublisher=$($BuildSpec.author)"
        "/DProjectUrl=$($BuildSpec.website)"
        "/DStagedPlugin=${StagedPlugin}"
        (Join-Path $PSScriptRoot 'Windows-Installer.iss')
    )
    Invoke-External $Compiler @CompilerArgs
    Log-Group
}

Package

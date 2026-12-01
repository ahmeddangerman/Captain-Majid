$ErrorActionPreference = 'Stop'

try {
    $game = $env:CAPTAIN_REVIEW_GAME
    $content = $env:CAPTAIN_REVIEW_CONTENT
    $distance = Join-Path $content 'pass-distance-20261109.cmjpdist'
    $velocity = Join-Path $content 'shot-velocity-20261111.cmjball'
    foreach ($file in $game, $distance, $velocity) {
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
            throw "Missing replay file $file"
        }
    }

    $selection = $env:CAPTAIN_REVIEW_SELECTION
    if (-not $selection) {
        Add-Type -AssemblyName System.Windows.Forms
        $dialog = New-Object System.Windows.Forms.OpenFileDialog
        try {
            $dialog.Title = 'Open a Classic recording'
            $dialog.Filter = 'Classic input log (inputs.tsv)|inputs.tsv'
            $sessions = Join-Path $content 'classic-playtests'
            $dialog.InitialDirectory = (Resolve-Path -LiteralPath $content).Path
            if (Test-Path -LiteralPath $sessions -PathType Container) {
                $dialog.InitialDirectory = (Resolve-Path -LiteralPath $sessions).Path
            }
            if ($dialog.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK) {
                exit 0
            }
            $selection = $dialog.FileName
        } finally {
            $dialog.Dispose()
        }
    }

    $recording = Get-Item -LiteralPath $selection
    if (-not $recording.PSIsContainer) {
        if ($recording.Name -ne 'inputs.tsv') {
            throw 'Select inputs.tsv or its recording folder.'
        }
        $recording = $recording.Directory
    }
    $pack = & (Join-Path $PSScriptRoot 'resolve_classic_recording_content.ps1') `
        -Recording $recording.FullName -Content $content -Distance $distance -Velocity $velocity
    $arguments = @(
        ('"{0}"' -f $pack)
        '--watch'
        ('"{0}"' -f $recording.FullName)
        '--distance'
        ('"{0}"' -f $distance)
        '--velocity'
        ('"{0}"' -f $velocity)
        '--aspect'
        '4:3'
    )
    # The launcher explicitly supplies the owning N restart provider for old
    # L/M recordings. Keep the recording's base identity and pack unchanged.
    $restartProvider = $env:CAPTAIN_REVIEW_RESTART_PROVIDER
    if ($restartProvider) {
        $packBytes = [System.IO.File]::ReadAllBytes($pack)
        if ($packBytes.Length -ge 8 -and ($packBytes[7] -eq 108 -or $packBytes[7] -eq 109)) {
            if (-not (Test-Path -LiteralPath $restartProvider -PathType Leaf)) {
                throw "Missing restart provider $restartProvider"
            }
            $arguments += @('--restart-provider', ('"{0}"' -f $restartProvider))
        }
    }
    Start-Process -FilePath $game -ArgumentList $arguments
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}

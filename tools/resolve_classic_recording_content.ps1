param(
    [Parameter(Mandatory=$true)][string]$Recording,
    [Parameter(Mandatory=$true)][string]$Content,
    [Parameter(Mandatory=$true)][string]$Distance,
    [Parameter(Mandatory=$true)][string]$Velocity
)
$ErrorActionPreference = 'Stop'

function Add-IdentityPart([System.IO.Stream]$Stream, [byte[]]$Bytes) {
    $Stream.WriteByte(1)
    $length = [BitConverter]::GetBytes([uint64]$Bytes.Length)
    $Stream.Write($length, 0, $length.Length)
    $Stream.Write($Bytes, 0, $Bytes.Length)
}

function Get-ContentIdentity([byte[]]$Pack, [byte[]]$DistancePart, [byte[]]$VelocityPart) {
    $stream = New-Object System.IO.MemoryStream
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $marker = [System.Text.Encoding]::ASCII.GetBytes('CMJCONTENT1')
        $stream.Write($marker, 0, $marker.Length)
        Add-IdentityPart $stream $Pack
        Add-IdentityPart $stream $DistancePart
        Add-IdentityPart $stream $VelocityPart
        $stream.Position = 0
        return [BitConverter]::ToString($sha.ComputeHash($stream))
    } finally {
        $sha.Dispose()
        $stream.Dispose()
    }
}

$saved = [System.IO.File]::ReadAllBytes((Join-Path $Recording 'start.cmjmatch'))
if ($saved.Length -lt 49 -or
    [System.Text.Encoding]::ASCII.GetString($saved, 0, 8) -cne 'CMJMATCH' -or
    $saved[8] -lt 1 -or $saved[8] -gt 20 -or
    ([uint64][BitConverter]::ToUInt32($saved, 9) + 17) -ne $saved.Length) {
    throw 'Invalid recording header.'
}
# This selects content from the declared identity. The native save reader still
# validates the CRC, full state and the identity against the chosen content.
$wanted = [BitConverter]::ToString($saved, 17, 32)
$distanceBytes = [System.IO.File]::ReadAllBytes($Distance)
$velocityBytes = [System.IO.File]::ReadAllBytes($Velocity)
foreach ($candidate in (Get-ChildItem -LiteralPath $Content -Filter '*.cmjpack' -File | Sort-Object FullName)) {
    $packBytes = [System.IO.File]::ReadAllBytes($candidate.FullName)
    if ((Get-ContentIdentity $packBytes $distanceBytes $velocityBytes) -ceq $wanted) {
        Write-Output $candidate.FullName
        exit 0
    }
}
throw 'No available content pack matches this recording.'

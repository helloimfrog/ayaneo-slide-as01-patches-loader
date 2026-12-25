<# :
@echo off
rem Installs Frog's Bootloader on the EFI partition of an AYANEO Slide (AS01).
rem Right-click, then "Run as administrator". Keeps every other boot entry.
rem Signs the loader and memtest with a key made on this machine. The EC flash tools stay unsigned on purpose.
setlocal
set "SELF=%~f0"
fltmc >nul 2>&1
if errorlevel 1 (
    echo STOP: right-click this file and choose Run as administrator
    pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Invoke-Expression (Get-Content -LiteralPath $env:SELF -Raw)"
echo.
pause
exit /b
#>
$ErrorActionPreference = 'Stop'
$Loader = '\EFI\AS01\loader.efi'
$KeyName = "CN=Frog's Bootloader key"
$Steps = @'

To let Secure Boot accept the loader, once:
  1. BIOS (Esc or Del at power-on) > Security > Secure Boot > Secure Boot Mode: Custom > Key Management
  2. Authorized Signatures (db) > Append > load from a file > EFI > AS01 > AS01.cer > Public Key Certificate
  3. Save and exit.
Never choose "Restore Factory Keys" or "Reset To Setup Mode": they delete the keys you already have.
'@

function Invoke-Tool([string]$Tool, [string[]]$Arguments) {
    $output = & $Tool $Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool $Arguments failed: $output" }
    $output
}

# Identifiers of the firmware boot entries that start our loader: our own, or with -Other those of
# systems that "Fix Invalid Signature" made start through it.
function Get-Entry([switch]$Other) {
    $text = (Invoke-Tool bcdedit '/enum', 'firmware') -join "`n"
    foreach ($block in $text -split "`n\s*`n") {
        if ($block.Contains("Frog's Bootloader") -eq $Other) { continue }
        if ($block.ToLower().Contains($Loader.ToLower()) -and $block -match '\{[0-9a-fA-F-]{36}\}') { $Matches[0] }
    }
}

function Remove-Entry { foreach ($id in @(Get-Entry)) { Invoke-Tool bcdedit '/delete', $id | Out-Null } }

function Test-Contains([byte[]]$All, [byte[]]$Part) {
    [BitConverter]::ToString($All).Contains([BitConverter]::ToString($Part))
}

$mounted = $null
$work = $null
try {
    $board = Get-ItemProperty 'HKLM:\HARDWARE\DESCRIPTION\System\BIOS'
    if ($board.BaseBoardManufacturer -ne 'AYANEO' -or $board.BaseBoardProduct -ne 'AS01') { throw 'this machine is not an AYANEO AS01' }
    $kit = Split-Path -Parent $env:SELF
    foreach ($line in Get-Content -LiteralPath (Join-Path $kit 'SHA256SUMS')) {
        $hash, $file = $line -split '  ', 2
        $path = Join-Path $kit $file
        if (-not (Test-Path -LiteralPath $path) -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $hash) { throw "$file is missing or damaged, copy the kit again" }
    }
    $action = Read-Host 'Press Enter to install or update, or type remove'
    if ($action -notin '', 'remove') { throw 'nothing was changed' }

    # The EFI partition may already have a letter.
    $esp = Get-PSDrive -PSProvider FileSystem | Where-Object { $_.Name.Length -eq 1 -and $_.Name -ne $env:SystemDrive[0] -and
        (Test-Path -LiteralPath "$($_.Name):\EFI\Microsoft\Boot\BCD") } | Select-Object -First 1 -ExpandProperty Name
    if (-not $esp) {
        $esp = 'S', 'T', 'U', 'V', 'W', 'X', 'Y' | Where-Object { -not (Test-Path -LiteralPath "${_}:\") } | Select-Object -First 1
        Invoke-Tool mountvol "${esp}:", '/S' | Out-Null
        $mounted = $esp
    }
    $here = "${esp}:\EFI\AS01"

    # Starting another program first changes what the TPM measures.
    $volume = try { Get-BitLockerVolume -MountPoint $env:SystemDrive } catch { $null }
    if (-not $volume) { Write-Host 'BitLocker state unknown: have your recovery key ready.' }
    elseif ($volume.ProtectionStatus -eq 'On') {
        Suspend-BitLocker -MountPoint $env:SystemDrive -RebootCount 2 | Out-Null
        Write-Host 'BitLocker is paused for the next 2 restarts. Have your recovery key ready anyway.'
    }

    if ($action -eq 'remove') {
        if (Get-Entry -Other) { throw 'some boot entries still start through the loader. In the loader: Tools, D, then X. Then run this again' }
        Remove-Entry
        if (Test-Path -LiteralPath $here) { Remove-Item -LiteralPath $here -Recurse -Force }
        Write-Host 'REMOVED. The other boot entries were not touched.'
        return
    }

    $cert = Get-ChildItem Cert:\LocalMachine\My | Where-Object { $_.Subject -eq $KeyName -and $_.HasPrivateKey } | Select-Object -First 1
    if (-not $cert) {
        $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $KeyName -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 `
            -KeyExportPolicy NonExportable -NotAfter (Get-Date).AddYears(20) -CertStoreLocation Cert:\LocalMachine\My
    }
    $secure = try { [bool](Confirm-SecureBootUEFI) } catch { $false }
    $trusted = try { Test-Contains (Get-SecureBootUEFI -Name db).Bytes $cert.RawData } catch { $false }

    New-Item -ItemType Directory -Force $here | Out-Null
    [IO.File]::WriteAllBytes("$here\AS01.cer", $cert.RawData)
    if ($secure -and -not $trusted) {
        Write-Host 'NOT INSTALLED YET: Secure Boot is on, and the firmware does not know the signing key.'
        Write-Host $Steps
        Write-Host 'Then run this file again. "shutdown /r /fw /t 0" restarts into the BIOS.'
        return
    }

    # Sign copies. A program name ending in .exe is what the signing cmdlet is made for.
    $work = Join-Path $env:TEMP ('as01-' + [guid]::NewGuid())
    New-Item -ItemType Directory $work | Out-Null
    foreach ($pair in @(@('EFI\BOOT\BOOTX64.EFI', 'loader'), @('EFI\AS01\memtest.efi', 'memtest'))) {
        $exe = Join-Path $work ($pair[1] + '.exe')
        Copy-Item -LiteralPath (Join-Path $kit $pair[0]) $exe
        Set-AuthenticodeSignature -FilePath $exe -Certificate $cert -HashAlgorithm SHA256 -IncludeChain All | Out-Null
        # The state is not "Valid": Windows itself does not trust this key, and need not.
        $signature = Get-AuthenticodeSignature -FilePath $exe
        if ($signature.Status -in 'NotSigned', 'HashMismatch' -or $signature.SignerCertificate.Thumbprint -ne $cert.Thumbprint) { throw "could not sign $($pair[1])" }
    }
    foreach ($name in 'loader', 'memtest') {
        Copy-Item -LiteralPath "$work\$name.exe" "$here\$name.new" -Force
        Move-Item -LiteralPath "$here\$name.new" "$here\$name.efi" -Force
    }
    if (Test-Path -LiteralPath "$here\ecflash") { Remove-Item -LiteralPath "$here\ecflash" -Recurse -Force }
    Copy-Item -LiteralPath (Join-Path $kit 'EFI\AS01\ecflash') $here -Recurse

    Remove-Entry
    $copied = (Invoke-Tool bcdedit '/copy', '{bootmgr}', '/d', "Frog's Bootloader") -join ' '
    if ($copied -notmatch '\{[0-9a-fA-F-]{36}\}') { throw "no boot entry was made: $copied" }
    $id = $Matches[0]
    Invoke-Tool bcdedit '/set', $id, 'path', $Loader | Out-Null
    Invoke-Tool bcdedit '/set', '{fwbootmgr}', 'displayorder', $id, '/addfirst' | Out-Null
    Write-Host "INSTALLED as $id, first in the boot order. The other entries are still there: F7 at power-on."
    if (-not $trusted) { Write-Host $Steps }
} catch {
    Write-Host "STOP: $_"
} finally {
    if ($work -and (Test-Path -LiteralPath $work)) { Remove-Item -LiteralPath $work -Recurse -Force }
    if ($mounted) { & mountvol "${mounted}:" /D }
}

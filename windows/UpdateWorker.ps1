Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Assert-AetherDirectories([string]$Path) {
    $d=[IO.DirectoryInfo]::new([IO.Path]::GetFullPath($Path))
    while($null -ne $d) {
        if(!$d.Exists -or ($d.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Unexpected installation directory'
        }
        $d=$d.Parent
    }
}
function Assert-AetherFile([string]$Path) {
    $f=[IO.FileInfo]::new($Path)
    if(!$f.Exists -or ($f.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Unexpected update file'
    }
}
function Assert-AetherPublisher([string]$Path,[string]$Expected) {
    Assert-AetherFile $Path
    $sig=Get-AuthenticodeSignature -LiteralPath $Path
    if($sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate) { throw 'Trusted signature required' }
    $sha=[Security.Cryptography.SHA256]::Create()
    try { $pin=[BitConverter]::ToString($sha.ComputeHash($sig.SignerCertificate.RawData)).Replace('-','').ToLowerInvariant() }
    finally { $sha.Dispose() }
    if($pin -cne $Expected) { throw 'Update publisher does not match installed Aether' }
}
function Assert-AetherPayload([IO.FileStream]$File,[long]$Length,[string]$Digest) {
    $File.Position=0
    if($File.Length -ne $Length -or (Get-FileHash -InputStream $File -Algorithm SHA256).Hash.ToLowerInvariant() -cne $Digest) {
        throw 'Update bytes did not match'
    }
}
# Separate disk transaction from installer/health mechanics. This function has
# no process/network capabilities of its own and uses sibling directory moves.
function Invoke-AetherSwap([string]$Install,[string]$Backup,[string]$Failed,[scriptblock]$InstallAndCheck) {
    Assert-AetherDirectories $Install
    foreach($reserved in @($Backup,$Failed)) {
        if(Test-Path -LiteralPath $reserved) { throw 'Update recovery slot already exists' }
        if([IO.Path]::GetDirectoryName($reserved) -ne [IO.Path]::GetDirectoryName($Install)) {
            throw 'Recovery slots must be on the install volume'
        }
    }
    [IO.Directory]::Move($Install,$Backup)
    try {
        if((& $InstallAndCheck) -ne $true) { throw 'New browser did not pass its startup check' }
        return $true
    } catch {
        if(Test-Path -LiteralPath $Install) {
            Assert-AetherDirectories $Install
            [IO.Directory]::Move($Install,$Failed)
        }
        [IO.Directory]::Move($Backup,$Install)
        return $false
    }
}
function Write-AetherMarker([string]$Path) {
    $f=[IO.File]::Open($Path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
    try { $f.Flush($true) } finally { $f.Dispose() }
}
function Invoke-AetherMain {
    $id=$env:AETHER_UP_TX; $old=$env:AETHER_UP_OLD; $tag=$env:AETHER_UP_TAG
    $digest=$env:AETHER_UP_DIGEST; $pin=$env:AETHER_UP_SIGNER
    $ver='(0|[1-9][0-9]{0,5})(\.(0|[1-9][0-9]{0,5})){2}'
    if($id -cnotmatch '\A[0-9a-f]{32}\z' -or $digest -cnotmatch '\A[0-9a-f]{64}\z' -or $pin -cnotmatch '\A[0-9a-f]{64}\z' -or
       $old -cnotmatch ('\A'+$ver+'\z') -or $tag -cnotmatch ('\Av'+$ver+'\z')) { throw 'Invalid update ticket' }
    $new=$tag.Substring(1)
    if([version]$new -le [version]$old) { throw 'Update must be newer' }
    $length=[long]$env:AETHER_UP_LENGTH
    if($length -lt 1 -or $length -gt 256MB) { throw 'Invalid size' }

    $local=[Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)
    $install=Join-Path $local 'Programs\Aether'
    $parentDir=[IO.Path]::GetDirectoryName($install)
    $stage=Join-Path $local 'Aether\update-stage'
    $tx=Join-Path $stage ('tx-'+$id)
    $exe=Join-Path $install 'Aether.exe'
    $installer=Join-Path $stage ('Aether-'+$tag+'-'+$digest+'.exe')
    $backup=Join-Path $parentDir ('Aether.previous-'+$id)
    $failed=Join-Path $parentDir ('Aether.failed-'+$id)
    Assert-AetherDirectories $tx
    Assert-AetherDirectories $install
    $application=Get-Process -Id ([int]$env:AETHER_UP_PID)
    if($application.MainModule.FileName -ne $exe -or $application.StartTime.ToUniversalTime().Ticks -ne [long]$env:AETHER_UP_START) {
        throw 'Wrong update owner'
    }
    Assert-AetherPublisher $exe $pin
    Assert-AetherFile $installer
    $lockPath=Join-Path $stage 'activation.lock'
    if(Test-Path -LiteralPath $lockPath) { Assert-AetherFile $lockPath }
    $lock=[IO.File]::Open($lockPath,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
    $payload=$null; $reopen=$false; $rollback=$false
    try {
        # Hold this handle until setup returns; Windows denies writes/deletes
        # while this handle is open, including between verification and launch.
        $payload=[IO.File]::Open($installer,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
        Assert-AetherPayload $payload $length $digest
        Assert-AetherPublisher $installer $pin
        Write-AetherMarker (Join-Path $tx 'ready')
        if(!$application.WaitForExit(45000)) { return }
        $consent=Join-Path $tx 'commit'
        Assert-AetherFile $consent
        $permit=[IO.File]::ReadAllBytes($consent)
        if($permit.Length -ne 1 -or $permit[0] -ne 0x41) { return }
        $reopen=$true
        $started=Invoke-AetherSwap $install $backup $failed {
            $log=Join-Path $tx 'setup.log'
            $setup=Start-Process -FilePath $installer -WorkingDirectory $tx -ArgumentList @(
                '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/NOCLOSEAPPLICATIONS',('/DIR="'+$install+'"'),('/LOG="'+$log+'"')) -PassThru -Wait
            if($setup.ExitCode -ne 0) { throw 'Aether setup failed' }
            Assert-AetherDirectories $install
            Assert-AetherPublisher $exe $pin
            $actual=[Diagnostics.FileVersionInfo]::GetVersionInfo($exe).ProductVersion.Split('+')[0]
            if(([version]$actual).ToString(3) -ne $new) { throw 'Wrong installed version' }
            Write-AetherMarker (Join-Path $tx 'awaiting-health')
            $child=Start-Process -FilePath $exe -WorkingDirectory $install -ArgumentList ('--update-health='+$id) -PassThru
            try {
                $limit=[DateTime]::UtcNow.AddSeconds(45)
                while([DateTime]::UtcNow -lt $limit -and !$child.HasExited) {
                    $health=Join-Path $tx 'healthy'
                    if(Test-Path -LiteralPath $health) { Assert-AetherFile $health; return $true }
                    Start-Sleep -Milliseconds 160
                }
                throw 'Updated Aether did not become ready'
            } catch {
                if(!$child.HasExited) { $child.Kill(); $child.WaitForExit(5000) | Out-Null }
                throw
            } finally { $child.Dispose() }
        }
        $rollback=!$started
        $reopen=$rollback
        if($started) { Write-AetherMarker (Join-Path $tx 'installed') }
    } catch {
        $note=Join-Path $tx 'update-error.txt'
        if(!(Test-Path -LiteralPath $note)) { [IO.File]::WriteAllText($note,$_.Exception.Message) }
        $rollback=$true
    } finally {
        if($null -ne $payload) { $payload.Dispose() }
        $lock.Dispose()
        $application.Dispose()
        if($reopen -and (Test-Path -LiteralPath $exe -PathType Leaf)) {
            try {
                $again=[Diagnostics.FileVersionInfo]::GetVersionInfo($exe).ProductVersion.Split('+')[0]
                if(([version]$again).ToString(3) -eq $old) {
                    Assert-AetherPublisher $exe $pin
                    $notice=Join-Path $stage 'rolled-back'
                    if($rollback -and !(Test-Path -LiteralPath $notice)) { Write-AetherMarker $notice }
                    Start-Process -FilePath $exe -WorkingDirectory $install | Out-Null
                }
            } catch { }
        }
    }
}

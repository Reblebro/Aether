# Only run on a blank GitHub-hosted Windows VM. Trust is current-user and temporary.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted'){throw 'Disposable hosted runner required'}
$root=Join-Path $env:LOCALAPPDATA 'Aether'
$install=Join-Path $env:LOCALAPPDATA 'Programs\Aether'
if((Test-Path $root) -or (Test-Path $install)){throw 'Fixture requires blank test paths'}
$workspace=(Resolve-Path '.').Path
$workerPath=Join-Path $workspace 'windows\UpdateWorker.ps1'
. $workerPath
$installer=(Resolve-Path 'dist/Aether-v0.3.970-Windows-x86_64.exe').Path
$certificate=Get-Item ('Cert:\CurrentUser\My\'+$env:AETHER_FIXTURE_CERT)
$thumb=$certificate.Thumbprint
$public=Join-Path $env:RUNNER_TEMP 'aether-ci-only.cer'
$tracked=@()
try {
    Export-Certificate -Cert $certificate -FilePath $public | Out-Null
    Import-Certificate -FilePath $public -CertStoreLocation Cert:\CurrentUser\Root | Out-Null
    Import-Certificate -FilePath $public -CertStoreLocation Cert:\CurrentUser\TrustedPublisher | Out-Null
    foreach($item in @('windows/previous/Aether.exe',$installer)) {
        $signed=Set-AuthenticodeSignature -FilePath $item -Certificate $certificate -HashAlgorithm SHA256
        if($signed.Status -ne 'Valid'){throw "CI fixture could not be signed: $($signed.Status)"}
    }
    $sha=[Security.Cryptography.SHA256]::Create()
    try{$pin=[BitConverter]::ToString($sha.ComputeHash($certificate.RawData)).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
    New-Item -ItemType Directory -Path $install | Out-Null
    Copy-Item 'windows/previous/*' $install -Recurse
    $exe=Join-Path $install 'Aether.exe'
    Assert-AetherPublisher $exe $pin
    Assert-AetherPublisher $installer $pin
    try{Assert-AetherPublisher $installer ('f'*64);throw 'Wrong publisher incorrectly accepted'}
    catch{if($_.Exception.Message -ne 'Update publisher does not match installed Aether'){throw}}
    $stage=Join-Path $root 'update-stage'
    New-Item -ItemType Directory -Path $stage -Force | Out-Null
    $env:AETHER_TEST_PROFILE=$root
    function Run-AetherSmoke([string]$Phase) {
        $p=Start-Process -FilePath $exe -ArgumentList "--self-test=$Phase" -PassThru
        try {
            if(!$p.WaitForExit(120000)){throw "WebView2 smoke timed out: $Phase"}
            if($p.ExitCode -ne 0 -or !(Test-Path (Join-Path $root "result-$Phase.txt"))) {
                $failure=Join-Path $root 'failure.txt'
                if(Test-Path $failure){Get-Content $failure | Write-Host}
                throw "WebView2 smoke failed: $Phase"
            }
        } finally { if(!$p.HasExited){$p.Kill()};$p.Dispose() }
    }
    function Invoke-FixtureUpgrade([string]$From,[string]$Tag,[Diagnostics.Process]$App) {
        $id=[Guid]::NewGuid().ToString('N')
        $tx=Join-Path $stage ('tx-'+$id)
        New-Item -ItemType Directory -Path $tx | Out-Null
        $sum=(Get-FileHash $installer).Hash.ToLowerInvariant()
        $dest=Join-Path $stage ("Aether-$Tag-$sum.exe")
        Copy-Item $installer $dest
        Write-AetherMarker (Join-Path $tx 'commit')
        $env:AETHER_UP_TX=$id
        $env:AETHER_UP_PID=[string]$App.Id
        $env:AETHER_UP_START=[string]$App.StartTime.ToUniversalTime().Ticks
        $env:AETHER_UP_OLD=$From
        $env:AETHER_UP_TAG=$Tag
        $env:AETHER_UP_DIGEST=$sum
        $env:AETHER_UP_LENGTH=[string](Get-Item $dest).Length
        $env:AETHER_UP_SIGNER=$pin
        $encoded=[Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes((Get-Content $workerPath -Raw)+[Environment]::NewLine+'Invoke-AetherMain'))
        $proc=Start-Process (Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe') -WorkingDirectory $tx -ArgumentList @('-NoProfile','-NonInteractive','-EncodedCommand',$encoded) -PassThru -RedirectStandardError (Join-Path $tx 'stderr.txt')
        try {
            $deadline=[DateTime]::UtcNow.AddSeconds(35)
            while(!(Test-Path (Join-Path $tx 'ready'))){
                if($proc.HasExited -or [DateTime]::UtcNow -gt $deadline){
                    Get-Content (Join-Path $tx 'stderr.txt') | Write-Host
                    throw 'Worker did not acknowledge the verified signed files'
                }
                Start-Sleep -Milliseconds 125
            }
            [IO.File]::WriteAllBytes((Join-Path $tx 'commit'),[byte[]]@(0x41))
            if(!$App.CloseMainWindow()){throw 'Old Aether did not have a window'}
            if(!$App.WaitForExit(30000)){throw 'Old Aether did not close'}
            if(!$proc.WaitForExit(150000)){throw 'Installer worker did not finish'}
            if(Test-Path (Join-Path $tx 'update-error.txt')){
                Get-Content (Join-Path $tx 'update-error.txt') | Write-Host
                throw 'Worker reported an unrecovered error'
            }
            return $tx
        } finally { $proc.Dispose() }
    }
    function Wait-FixtureBrowser([int]$Exclude=0) {
        $deadline=[DateTime]::UtcNow.AddSeconds(35)
        do {
            $p=Get-Process -Name Aether -ErrorAction SilentlyContinue | Where-Object {$_.Id -ne $Exclude -and $_.MainWindowHandle -ne 0 -and $_.Path -eq $exe} | Select-Object -First 1
            if($null -ne $p){return $p}
            Start-Sleep -Milliseconds 160
        } while([DateTime]::UtcNow -lt $deadline)
        throw 'Aether window not found'
    }
    Run-AetherSmoke 'write'
    $old=Start-Process $exe -PassThru
    $tracked+=$old
    $old=Wait-FixtureBrowser
    $tx=Invoke-FixtureUpgrade '0.3.36' 'v0.3.970' $old
    if(!(Test-Path (Join-Path $tx 'healthy')) -or !(Test-Path (Join-Path $tx 'installed'))){throw 'No confirmed startup receipt'}
    $updated=Wait-FixtureBrowser $old.Id
    $tracked+=$updated
    $currentHash=(Get-FileHash $exe).Hash
    Write-Host 'PASS real signed installer, restart, and WebView2 health receipt'
    $bad=Invoke-FixtureUpgrade '0.3.970' 'v0.3.971' $updated
    if(Test-Path (Join-Path $bad 'installed')){throw 'Wrong-version install was accepted'}
    $restored=Wait-FixtureBrowser $updated.Id
    $tracked+=$restored
    if((Get-FileHash $exe).Hash -ne $currentHash){throw 'Previous signed executable was not restored'}
    if(!$restored.CloseMainWindow() -or !$restored.WaitForExit(30000)){throw 'Restored browser did not close'}
    Run-AetherSmoke 'read'
    Write-Host 'PASS rollback preserved exact prior executable, tabs and test sign-in cookie'
} finally {
    foreach($p in $tracked){try{if(!$p.HasExited){$p.CloseMainWindow() | Out-Null}}catch{}}
    foreach($store in @('My','Root','TrustedPublisher')) {
        Remove-Item "Cert:\CurrentUser\$store\$thumb" -ErrorAction SilentlyContinue
    }
    Remove-Item $public -ErrorAction SilentlyContinue
}

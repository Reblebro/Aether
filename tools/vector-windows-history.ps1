# Controlled hosted-runner witness only. No automatic update or signer bypass.
param([Parameter(Mandatory=$true)][string]$OldInstaller,
      [Parameter(Mandatory=$true)][string]$CandidateInstaller)
$ErrorActionPreference='Stop'
$old=Resolve-Path $OldInstaller
$new=Resolve-Path $CandidateInstaller
function Assert-FileIdentity($path,$size,$sha) {
    if((Get-Item $path).Length -ne $size -or (Get-FileHash $path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $sha) {throw "Installer identity mismatch"}
}
Assert-FileIdentity $old 57408744 'eca800e849c9f2d8237d63811f0f70cb2196525062de03bb9242e36425200f47'
Assert-FileIdentity $new 57402979 '94cc7f623c9630ae0ca01af5c6e9159bd88281a7fc48b3c1853152848ad4c463'
$profile=Join-Path $env:RUNNER_TEMP 'VectorWindowsHistory'
$receipt=Join-Path (Get-Location) 'vector-windows-receipt'
New-Item -ItemType Directory -Path $receipt | Out-Null
if(Test-Path $profile){throw 'Require fresh isolated profile'}
$env:AETHER_TEST_PROFILE=$profile
$root=Join-Path $env:LOCALAPPDATA 'Programs\Aether'
$exe=Join-Path $root 'Aether.exe'
$dll=Join-Path $root 'Aether.dll'
if(Test-Path $exe){throw 'Require fresh hosted installation'}
function Run-Bounded($program,$arguments,$timeout) {
    $p=Start-Process -FilePath $program -ArgumentList $arguments -PassThru
    if(!$p.WaitForExit($timeout)){$p.Kill();throw "Process timeout"}
    if($p.ExitCode -ne 0){throw "Process exit $($p.ExitCode)"}
}
function Install($installer,$label,$version) {
    $log=Join-Path $receipt "$label-install.log"
    Run-Bounded $installer @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART',('/LOG="'+$log+'"')) 180000
    if(!(Test-Path $exe)){throw 'Installed executable missing'}
    $actual=[System.Reflection.AssemblyName]::GetAssemblyName($dll).Version.ToString(3)
    if($actual -ne $version){throw "Installed version $actual expected $version"}
    Write-Host "PASS explicit fixture install $label version $actual"
}
function Smoke($phase,$label) {
    foreach($name in @("result-$phase.txt","assertions-$phase.txt",'failure.txt')){
        Remove-Item (Join-Path $profile $name) -ErrorAction SilentlyContinue
    }
    try{
        Run-Bounded $exe @("--self-test=$phase") 120000
        if((Get-Content (Join-Path $profile "result-$phase.txt") -Raw).Trim() -ne 'PASS'){throw "Smoke receipt missing"}
        $assertions=Get-Content (Join-Path $profile "assertions-$phase.txt") -Raw
        if($phase -eq 'read' -and ($assertions -notmatch 'PASS restored tab order, blank slot and selected index' -or $assertions -notmatch 'PASS persistent cookie')){throw 'Missing restored-profile assertion'}
        Copy-Item (Join-Path $profile "assertions-$phase.txt") (Join-Path $receipt "$label-assertions.txt")
        Write-Host $assertions
    }catch{
        if(Test-Path (Join-Path $profile 'failure.txt')){Copy-Item (Join-Path $profile 'failure.txt') (Join-Path $receipt "$label-failure.txt")}
        throw
    }
}
function SessionHash { (Get-FileHash (Join-Path $profile 'session.json') -Algorithm SHA256).Hash }
function Uninstall($label) {
    # Inno Setup can allocate unins001.exe after a previous uninstall.
    # Resolve the product's own registered uninstaller, not a guessed suffix
    # or an arbitrary registry-supplied command line.
    $key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{65E76C2D-86B3-4827-9092-5157EE0F4200}_is1'
    $registered=(Get-ItemProperty -LiteralPath $key -Name UninstallString).UninstallString
    if($registered -notmatch '^"([^"]+)"
Install $old 'historical' '0.3.14'
Smoke 'write' 'historical'
$before=SessionHash
Install $new 'upgrade' '0.3.16'
if((SessionHash) -ne $before){throw 'Installer changed saved session'}
Smoke 'read' 'upgrade'
$before=SessionHash
# Explicit manual recovery, not an in-app transactional downgrade.
Uninstall 'candidate'
if((SessionHash) -ne $before){throw 'Uninstaller changed saved session'}
Install $old 'manual-restore' '0.3.14'
if((SessionHash) -ne $before){throw 'Restore installer changed saved session'}
Smoke 'read' 'manual-restore'
Uninstall 'historical'
if(!(Test-Path (Join-Path $profile 'session.json'))){throw 'Profile lost'}
[ordered]@{schema=1;candidate_source='f46b6bf2c914c2fba1a3dd9ed193c67c4d10d019';candidate_run=46766826947;candidate_artifact=15549258555;candidate_sha256='94cc7f623c9630ae0ca01af5c6e9159bd88281a7fc48b3c1853152848ad4c463';historical_sha256='eca800e849c9f2d8237d63811f0f70cb2196525062de03bb9242e36425200f47';old_to_new=$true;manual_reinstall_restore=$true;session_order_and_cookie_preserved=$true;automatic_rollback=$false;trusted_publisher_validated=$false;production_authorized=$false} | ConvertTo-Json | Set-Content (Join-Path $receipt 'receipt.json')
Get-Content (Join-Path $receipt 'receipt.json')
){throw 'Unexpected uninstaller command'}
    $uninstaller=[IO.Path]::GetFullPath($Matches[1])
    if([IO.Path]::GetDirectoryName($uninstaller) -ne [IO.Path]::GetFullPath($root) -or [IO.Path]::GetFileName($uninstaller) -notmatch '^unins[0-9]{3}\.exe
Install $old 'historical' '0.3.14'
Smoke 'write' 'historical'
$before=SessionHash
Install $new 'upgrade' '0.3.16'
if((SessionHash) -ne $before){throw 'Installer changed saved session'}
Smoke 'read' 'upgrade'
$before=SessionHash
# Explicit manual recovery, not an in-app transactional downgrade.
Uninstall 'candidate'
if((SessionHash) -ne $before){throw 'Uninstaller changed saved session'}
Install $old 'manual-restore' '0.3.14'
if((SessionHash) -ne $before){throw 'Restore installer changed saved session'}
Smoke 'read' 'manual-restore'
Uninstall 'historical'
if(!(Test-Path (Join-Path $profile 'session.json'))){throw 'Profile lost'}
[ordered]@{schema=1;candidate_source='f46b6bf2c914c2fba1a3dd9ed193c67c4d10d019';candidate_run=46766826947;candidate_artifact=15549258555;candidate_sha256='94cc7f623c9630ae0ca01af5c6e9159bd88281a7fc48b3c1853152848ad4c463';historical_sha256='eca800e849c9f2d8237d63811f0f70cb2196525062de03bb9242e36425200f47';old_to_new=$true;manual_reinstall_restore=$true;session_order_and_cookie_preserved=$true;automatic_rollback=$false;trusted_publisher_validated=$false;production_authorized=$false} | ConvertTo-Json | Set-Content (Join-Path $receipt 'receipt.json')
Get-Content (Join-Path $receipt 'receipt.json')
){throw 'Uninstaller outside expected product directory'}
    $item=Get-Item -LiteralPath $uninstaller
    if($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Unsafe uninstaller path'}
    if(!(Test-Path -LiteralPath ([IO.Path]::ChangeExtension($uninstaller,'.dat')) -PathType Leaf)){throw 'Uninstaller data missing'}
    Write-Host "Registered $label uninstaller: $($item.Name)"
    $log=Join-Path $receipt "$label-uninstall.log"
    Run-Bounded $uninstaller @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART',('/LOG="'+$log+'"')) 180000
    if(Test-Path $exe){throw 'Uninstallation failed'}
    if(Test-Path -LiteralPath $key){throw 'Uninstall registration remained'}
}
Install $old 'historical' '0.3.14'
Smoke 'write' 'historical'
$before=SessionHash
Install $new 'upgrade' '0.3.16'
if((SessionHash) -ne $before){throw 'Installer changed saved session'}
Smoke 'read' 'upgrade'
$before=SessionHash
# Explicit manual recovery, not an in-app transactional downgrade.
Uninstall 'candidate'
if((SessionHash) -ne $before){throw 'Uninstaller changed saved session'}
Install $old 'manual-restore' '0.3.14'
if((SessionHash) -ne $before){throw 'Restore installer changed saved session'}
Smoke 'read' 'manual-restore'
Uninstall 'historical'
if(!(Test-Path (Join-Path $profile 'session.json'))){throw 'Profile lost'}
[ordered]@{schema=1;candidate_source='f46b6bf2c914c2fba1a3dd9ed193c67c4d10d019';candidate_run=46766826947;candidate_artifact=15549258555;candidate_sha256='94cc7f623c9630ae0ca01af5c6e9159bd88281a7fc48b3c1853152848ad4c463';historical_sha256='eca800e849c9f2d8237d63811f0f70cb2196525062de03bb9242e36425200f47';old_to_new=$true;manual_reinstall_restore=$true;session_order_and_cookie_preserved=$true;automatic_rollback=$false;trusted_publisher_validated=$false;production_authorized=$false} | ConvertTo-Json | Set-Content (Join-Path $receipt 'receipt.json')
Get-Content (Join-Path $receipt 'receipt.json')

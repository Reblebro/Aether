# Stable release only. Do not log the certificate material or password.
param([Parameter(Mandatory=$true)][string]$Target)
$ErrorActionPreference='Stop'
if([string]::IsNullOrWhiteSpace($env:AETHER_WINDOWS_SIGN_PFX_B64) -or [string]::IsNullOrWhiteSpace($env:AETHER_WINDOWS_SIGN_PFX_PASSWORD)){
    throw 'Stable Windows signing is not configured. No unsigned stable publication.'
}
$targetPath=(Resolve-Path -LiteralPath $Target).Path
$path=Join-Path $env:RUNNER_TEMP ('aether-sign-'+[Guid]::NewGuid().ToString('N')+'.pfx')
$imported=@()
try {
    [IO.File]::WriteAllBytes($path,[Convert]::FromBase64String($env:AETHER_WINDOWS_SIGN_PFX_B64))
    $password=ConvertTo-SecureString $env:AETHER_WINDOWS_SIGN_PFX_PASSWORD -AsPlainText -Force
    $imported=@(Import-PfxCertificate -FilePath $path -CertStoreLocation Cert:\CurrentUser\My -Password $password)
    $signers=@($imported | Where-Object {$_.HasPrivateKey})
    if($signers.Count -ne 1){throw 'Expected one configured signing certificate'}
    $signer=$signers[0]
    $sdk=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Windows Kits\10\bin'
    $tool=Get-ChildItem -Path $sdk -Filter signtool.exe -Recurse -File |
        Where-Object {$_.DirectoryName -match '\\x64$'} | Sort-Object FullName -Descending | Select-Object -First 1
    if(!$tool){throw 'Windows signing tool unavailable'}
    & $tool.FullName sign /sha1 $signer.Thumbprint /s My /fd SHA256 /tr https://timestamp.digicert.com /td SHA256 $targetPath
    if($LASTEXITCODE -ne 0){throw 'Authenticode signing failed'}
    $signature=Get-AuthenticodeSignature -LiteralPath $targetPath
    if($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Thumbprint -ne $signer.Thumbprint){throw 'Signature is not valid under Windows trust policy'}
    Write-Host 'Verified trusted Authenticode signature'
} finally {
    Remove-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    foreach($cert in $imported){Remove-Item -LiteralPath ("Cert:\CurrentUser\My\"+$cert.Thumbprint) -Force -ErrorAction SilentlyContinue}
}

#Creates the self-signed code-signing certificate the packages are signed with:
#CN=Axodox, RSA 3072, SHA-256, valid ten years, exported to Packaging\key.pfx (gitignored, kept on the signing PC).
#The subject must stay CN=Axodox: the MSIX manifest's Publisher is CN=Axodox, which the signing certificate must match.
#Prints the base64 of the .pfx for the CI secret WIREBAR_CERT_PFX; the password is the WIREBAR_CERT_PW secret.
#Examples:
#  .\Packaging\New-SigningKey.ps1                   (prompts for the password, writes Packaging\key.pfx)
#  .\Packaging\New-SigningKey.ps1 -Years 10
param(
  [string]$Subject = "CN=Axodox",
  [int]$Years = 10,
  [string]$OutputFile = (Join-Path $PSScriptRoot "key.pfx")
)

$ErrorActionPreference = "Stop"

if (Test-Path $OutputFile) { throw "$OutputFile already exists; delete it first to replace the certificate." }
$password = Read-Host "Password for $OutputFile" -AsSecureString

#The certificate, in the user's store; exportable so it can be written to the .pfx
$certificate = New-SelfSignedCertificate -Type CodeSigningCert -Subject $Subject `
  -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 -KeyExportPolicy Exportable `
  -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears($Years)

Export-PfxCertificate -Cert $certificate -FilePath $OutputFile -Password $password | Out-Null

#The CI secret: WIREBAR_CERT_PFX is the base64 of the .pfx, WIREBAR_CERT_PW its password
$base64 = [Convert]::ToBase64String([IO.File]::ReadAllBytes($OutputFile))
Set-Clipboard $base64

Write-Host "Created $Subject ($($certificate.Thumbprint)), valid until $($certificate.NotAfter.ToString('yyyy-MM-dd'))." -ForegroundColor Green
Write-Host "Wrote $OutputFile; its base64 (WIREBAR_CERT_PFX) is on the clipboard. Set WIREBAR_CERT_PW to the password." -ForegroundColor Green

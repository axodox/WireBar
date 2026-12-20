#Builds the sideloading packages in artifacts: per platform, the MSIX package the build makes (WireBar.App's, with the
#tray app in it) and a zip of the symbols; an MSIX bundle of the platforms; the framework packages it depends on
#(WinUI 2.8 and the Visual C++ runtime for UWP and for desktop apps), which Install.ps1 and the .appinstaller file install
#with it; and the .appinstaller file, for GitHub releases.
#Signed with Packaging\key.pfx, the self-signed CN=Axodox certificate, whose password is in the WIREBAR_CERT_PW
#environment variable; without it, with a CN=Axodox code-signing certificate from the user's store; without either,
#unsigned.
#With -Store, instead the Microsoft Store upload, artifacts\store\WireBar-<version>.msixupload: the platforms' packages
#with the Store's identity (the name and publisher Partner Center reserved), unsigned, as the Store signs them, in a
#bundle, with their symbols. The Store installs the frameworks itself.
#Examples:
#  .\package.ps1                                   (Release, x64 and ARM64, signed, timestamped)
#  .\package.ps1 -Store -Build 42                  (the Store upload of version 0.1.42; every upload's must be higher)
#  .\package.ps1 -Build 42                         (version 0.1.42: WireBar-0.1.42.msixbundle, ...)
#  .\package.ps1 -Platforms x64 -SkipBuild         (the version the built package has)
#  .\package.ps1 -CertificateSubject "" -CertificateFile ""   (unsigned)
param(
  [string[]]$Platforms = @("x64", "ARM64"),
  [string]$CertificateFile = (Join-Path $PSScriptRoot "Packaging\key.pfx"),
  [string]$CertificatePassword = $env:WIREBAR_CERT_PW,
  [string]$CertificateSubject = "CN=Axodox",
  [string]$TimestampUrl = "http://timestamp.digicert.com",
  [switch]$SkipBuild,
  [int]$Build = -1,         #without -SkipBuild: the version's build number (Build\WireBar.Cpp.props), CI's; default 0
  [string]$ReleaseTag = "",  #the GitHub release the bundle is published in; default v<version>
  [switch]$Store,
  [string]$StoreName = "10315Axodox.WireBar",  #Partner Center's Product Identity: Package/Identity/Name
  [string]$StorePublisher = "CN=FF258EBB-588C-4B1D-B2A4-8EE2A896DDA8"  #and Package/Identity/Publisher
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$artifacts = Join-Path $root "artifacts"
if ($Store) { $artifacts = Join-Path $artifacts "store" }
if ($Build -ge 0) { $env:WireBarBuild = "$Build" }

#The repository the releases are published in, for the .appinstaller file
$releases = "https://github.com/axodox/WireBar/releases"

#Tools
$kitBin = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\bin"
$signTool = Get-ChildItem $kitBin -Filter signtool.exe -Recurse | Where-Object { $_.FullName -match "\\x64\\" } | Sort-Object FullName -Descending | Select-Object -First 1
$makeAppx = Get-ChildItem $kitBin -Filter makeappx.exe -Recurse | Where-Object { $_.FullName -match "\\x64\\" } | Sort-Object FullName -Descending | Select-Object -First 1

function Sign([string[]]$files)
{
  if (-not $certificate) { return }
  $arguments = @("sign", "/fd", "SHA256")
  if ($pfx) { $arguments += @("/f", $pfx, "/p", $CertificatePassword) }
  else { $arguments += @("/sha1", $certificate.Thumbprint, "/s", "My") }
  if ($TimestampUrl) { $arguments += @("/tr", $TimestampUrl, "/td", "SHA256") }
  & $signTool.FullName @arguments @files | Out-Host
  if ($LASTEXITCODE -ne 0) { throw "Signing failed: $files" }
}

#The certificate file, if its password is known; else the newest valid code-signing certificate with the subject, from
#the user's store
$certificate = $null
$pfx = $null
if ($Store) { }
elseif ($CertificateFile -and (Test-Path $CertificateFile) -and $CertificatePassword)
{
  #(Get-PfxCertificate takes a password only from PowerShell 6.1 on; CI may run Windows PowerShell 5.1)
  $certificate = New-Object Security.Cryptography.X509Certificates.X509Certificate2 -ArgumentList (Resolve-Path $CertificateFile).Path, $CertificatePassword
  $pfx = $CertificateFile
}
elseif ($CertificateFile -and (Test-Path $CertificateFile))
{
  Write-Warning "$CertificateFile needs its password in WIREBAR_CERT_PW (or -CertificatePassword); trying the certificate store."
}

if (-not $Store -and -not $certificate -and $CertificateSubject)
{
  $certificate = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert | Where-Object { $_.Subject -eq $CertificateSubject -and $_.NotAfter -gt (Get-Date) -and $_.HasPrivateKey } |
    Sort-Object NotAfter -Descending | Select-Object -First 1
  if (-not $certificate) { Write-Warning "No valid code-signing certificate '$CertificateSubject' in Cert:\CurrentUser\My; the packages stay unsigned." }
}

#Only this run's files: the names have the version, so earlier runs' would stay next to them
New-Item $artifacts -ItemType Directory -Force | Out-Null
Remove-Item (Join-Path $artifacts "WireBar-*"), (Join-Path $artifacts "*.appx") -Recurse -ErrorAction SilentlyContinue
Remove-Item (Join-Path $artifacts "bundle"), (Join-Path $artifacts "release") -Recurse -Force -ErrorAction SilentlyContinue
New-Item (Join-Path $artifacts "bundle") -ItemType Directory | Out-Null

#The certificate's public part and the script which installs the package with it: a self-signed package installs once
#its certificate is trusted, in Cert:\LocalMachine\TrustedPeople (administrator, once per PC)
if ($certificate)
{
  [IO.File]::WriteAllBytes((Join-Path $artifacts "WireBar.cer"), $certificate.Export([Security.Cryptography.X509Certificates.X509ContentType]::Cert))
  Copy-Item (Join-Path $root "Packaging\Install.ps1") $artifacts
}

$packageVersion = $null
$version = $null
$dependencies = @()
foreach ($platform in $Platforms)
{
  if (-not $SkipBuild)
  {
    & (Join-Path $root "build.ps1") -Configurations Release -Platforms $platform
    if (-not $?) { throw "Building Release $platform failed." }
  }

  #The package the build made, and the version it has (WireBar.exe's, which the build stamps on the package)
  $output = Join-Path $root "bin\$platform\Release"
  $info = (Get-Item (Join-Path $output "WireBar\WireBar.exe")).VersionInfo
  $platformVersion = "{0}.{1}.{2}.0" -f $info.FileMajorPart, $info.FileMinorPart, $info.FileBuildPart
  if ($packageVersion -and $packageVersion -ne $platformVersion) { throw "The $platform binaries are version $platformVersion, the others $packageVersion." }
  if (-not $packageVersion)
  {
    $packageVersion = $platformVersion
    $version = "{0}.{1}.{2}" -f $info.FileMajorPart, $info.FileMinorPart, $info.FileBuildPart
    if (-not $ReleaseTag) { $ReleaseTag = "v$version" }
    Write-Host "Version $packageVersion" -ForegroundColor Magenta
  }

  #(Named after Package.appxmanifest's version, which the build replaces inside the package only)
  $built = Get-ChildItem (Join-Path $root "obj\$platform\Release\AppPackages") -Recurse -Filter "*_$platform.msix" -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
  if (-not $built) { throw "No $platform package in obj\$platform\Release\AppPackages." }
  $packageFolder = $built.DirectoryName
  $built = $built.FullName

  $msix = Join-Path $artifacts "bundle\WireBar-$version-$platform.msix"
  if ($Store)
  {
    #The package again, with the Store's identity in its manifest; makeappx makes its block map and content types anew
    $unpacked = Join-Path $artifacts "WireBar-$platform"
    & $makeAppx.FullName unpack /o /p $built /d $unpacked | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Unpacking the $platform package failed." }
    Remove-Item (Join-Path $unpacked "AppxBlockMap.xml"), (Join-Path $unpacked "[[]Content_Types[]].xml"), (Join-Path $unpacked "AppxSignature.p7x"), (Join-Path $unpacked "AppxMetadata") -Recurse -ErrorAction SilentlyContinue
    $manifestFile = Join-Path $unpacked "AppxManifest.xml"
    $manifestText = [IO.File]::ReadAllText($manifestFile)
    $identity = [regex]::Match($manifestText, "<Identity\b[^>]*>")
    if (-not $identity.Success) { throw "No Identity in the $platform package's manifest." }
    $storeIdentity = $identity.Value -replace '\bName="[^"]*"', "Name=`"$StoreName`"" -replace '\bPublisher="[^"]*"', "Publisher=`"$StorePublisher`""
    [IO.File]::WriteAllText($manifestFile, $manifestText.Remove($identity.Index, $identity.Length).Insert($identity.Index, $storeIdentity), (New-Object Text.UTF8Encoding $false))
    & $makeAppx.FullName pack /o /d $unpacked /p $msix | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Packing the $platform Store package failed." }
    Remove-Item $unpacked -Recurse -Force
    Write-Host ("{0}: {1:N1} MB, as {2}" -f (Split-Path $msix -Leaf), ((Get-Item $msix).Length / 1MB), $StoreName) -ForegroundColor Green

    #Its symbols, which the build makes next to the package, named after it
    $symbols = Get-ChildItem $packageFolder -Filter "*_$platform.appxsym" | Select-Object -First 1
    if (-not $symbols) { throw "No $platform symbols (.appxsym) in $packageFolder." }
    Copy-Item $symbols.FullName (Join-Path $artifacts "WireBar-$version-$platform.appxsym")
    continue
  }

  Copy-Item $built $msix
  if ($certificate) { Write-Host "Signing $platform with $($certificate.Subject) ($($certificate.Thumbprint))..." -ForegroundColor Magenta }
  Sign @($msix)
  Write-Host ("{0}: {1:N1} MB" -f (Split-Path $msix -Leaf), ((Get-Item $msix).Length / 1MB)) -ForegroundColor Green

  #The framework packages, which the build collects next to its package; signed by Microsoft
  foreach ($dependency in Get-ChildItem (Join-Path $packageFolder "Dependencies\$($platform.ToLower())") -Filter *.appx)
  {
    #WinUI's has the same name on every platform
    $name = if ($dependency.Name -match "\.$platform\.") { $dependency.Name } else { $dependency.BaseName + ".$($platform.ToLower()).appx" }
    Copy-Item $dependency.FullName (Join-Path $artifacts $name)
    $dependencies += $name
  }

  #The symbols of the binaries
  $symbols = Join-Path $artifacts "WireBar-$version-$platform-symbols.zip"
  $pdbs = @((Join-Path $output "WireBar\WireBar.pdb"), (Join-Path $output "WireBar.App\WireBar.App.pdb")) | Where-Object { Test-Path $_ }
  Compress-Archive -Path $pdbs -DestinationPath $symbols -CompressionLevel Optimal
}

#The bundle of the platforms' packages
$bundle = Join-Path $artifacts "WireBar-$version.msixbundle"
& $makeAppx.FullName bundle /o /bv $packageVersion /d (Join-Path $artifacts "bundle") /p $bundle | Out-Host
if ($LASTEXITCODE -ne 0) { throw "Bundling the MSIX packages failed." }
Sign @($bundle)

#The Store upload: the bundle and the symbols, zipped
if ($Store)
{
  $upload = Join-Path $artifacts "WireBar-$version.msixupload"
  $zip = Join-Path $artifacts "WireBar-$version.zip"
  Compress-Archive -Path (@($bundle) + @(Get-ChildItem $artifacts -Filter "*.appxsym" | ForEach-Object { $_.FullName })) -DestinationPath $zip -CompressionLevel Optimal
  Move-Item $zip $upload -Force
  Write-Host ("{0}: {1:N1} MB, for Partner Center's Packages page" -f (Split-Path $upload -Leaf), ((Get-Item $upload).Length / 1MB)) -ForegroundColor Green
  Write-Host "Done." -ForegroundColor Green
  return
}

#The .appinstaller file, which installs and updates the bundle and its frameworks from the releases
$dependencyEntries = foreach ($name in $dependencies)
{
  $manifest = & {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [IO.Compression.ZipFile]::OpenRead((Join-Path $artifacts $name))
    try { [xml](New-Object IO.StreamReader ($zip.GetEntry("AppxManifest.xml").Open())).ReadToEnd() } finally { $zip.Dispose() }
  }
  $identity = $manifest.Package.Identity
  "    <Package Name=`"$($identity.Name)`" Publisher=`"$($identity.Publisher)`" Version=`"$($identity.Version)`" ProcessorArchitecture=`"$($identity.ProcessorArchitecture)`" Uri=`"$releases/download/$ReleaseTag/$name`" />"
}

$appInstaller = Join-Path $artifacts "WireBar.appinstaller"
(Get-Content (Join-Path $root "Packaging\WireBar.appinstaller") -Raw).Replace('$Version$', $packageVersion).
  Replace('$Bundle$', "$releases/download/$ReleaseTag/WireBar-$version.msixbundle").
  Replace('$Self$', "$releases/latest/download/WireBar.appinstaller").
  Replace('$Dependencies$', ($dependencyEntries -join "`r`n")) |
  Set-Content $appInstaller -Encoding utf8 -NoNewline
Write-Host ("{0}: {1:N1} MB, and {2}" -f (Split-Path $bundle -Leaf), ((Get-Item $bundle).Length / 1MB), (Split-Path $appInstaller -Leaf)) -ForegroundColor Green

Write-Host "Done." -ForegroundColor Green

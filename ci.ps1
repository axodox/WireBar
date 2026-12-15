#The CI build (GitHub Actions: .github\workflows\build.yml): builds Release for x64 and ARM64 and makes the signed
#packages in artifacts (package.ps1), versioned <major>.<minor>.<build>.0 with the CI's run number as the build (the
#binaries' through WireBarBuild, Build\WireBar.Cpp.props), named and tagged <major>.<minor>.<build>.
#The signing certificate comes from the repository's secrets: WIREBAR_CERT_PFX (Packaging\key.pfx, base64) and
#WIREBAR_CERT_PW (its password); without them the packages are unsigned.
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

$props = Get-Content (Join-Path $root "Build\WireBar.Cpp.props") -Raw
$majorMinor = [regex]::Match($props, "<WireBarMajorMinor>([^<]+)</WireBarMajorMinor>").Groups[1].Value
if (-not $majorMinor) { throw "No WireBarMajorMinor in Build\WireBar.Cpp.props." }
$build = if ($env:GITHUB_RUN_NUMBER) { [int]$env:GITHUB_RUN_NUMBER } else { 0 }
$version = "$majorMinor.$build"
$env:WireBarBuild = "$build"

#master's builds are releases, tagged v<version>; other branches' are prereleases, tagged with the branch too (the
#.appinstaller file's update address, latest/download, finds releases only)
$branch = "$env:GITHUB_REF_NAME"
$isRelease = (-not $branch) -or $branch -eq "master"
$tag = if ($isRelease) { "v$version" } else { "v$version-" + ($branch -replace "[^A-Za-z0-9.-]", "-") }
$kind = if ($isRelease) { "release" } else { "prerelease" }
if ($env:GITHUB_OUTPUT)
{
  Add-Content $env:GITHUB_OUTPUT "tag=$tag"
  Add-Content $env:GITHUB_OUTPUT "kind=$kind"
}

$certificate = Join-Path $root "Packaging\key.pfx"
if ($env:WIREBAR_CERT_PFX)
{
  [IO.File]::WriteAllBytes($certificate, [Convert]::FromBase64String($env:WIREBAR_CERT_PFX))
}

try
{
  & (Join-Path $root "build.ps1") -Configurations Release -Platforms x64, ARM64
  if (-not $?) { throw "The build failed." }

  & (Join-Path $root "package.ps1") -Platforms x64, ARM64 -SkipBuild -ReleaseTag $tag
  if (-not $?) { throw "Packaging failed." }

  #What a GitHub release gets, in one folder (the CI's Packages artifact)
  $release = Join-Path $root "artifacts\release"
  New-Item $release -ItemType Directory -Force | Out-Null
  Copy-Item (Join-Path $root "artifacts\*") $release -Include "WireBar-*.msixbundle", "WireBar-*-symbols.zip", "*.appx", "WireBar.appinstaller", "WireBar.cer", "Install.ps1"
}
finally
{
  #The private key goes as soon as it is not needed
  if ($env:WIREBAR_CERT_PFX) { Remove-Item $certificate -ErrorAction SilentlyContinue }
}

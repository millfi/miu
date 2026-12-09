param(
    [string]$Certificate = 'miu-development.pfx',
    [string]$PasswordFile = 'miu-development-password.txt',
    [string]$CertificateThumbprint
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$manifest = [xml](Get-Content -LiteralPath (Join-Path $root 'package\Package.appxmanifest') -Raw)
$publisher = $manifest.Package.Identity.Publisher
$output = Join-Path $root 'package\AppPackages\Development'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$artifactOutput = Join-Path $root 'out'
New-Item -ItemType Directory -Force -Path $artifactOutput | Out-Null

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found. Install Visual Studio and Windows application packaging tools.' }

if ($CertificateThumbprint) {
    $cert = Get-Item "Cert:\CurrentUser\My\$CertificateThumbprint"
    if (-not $cert.HasPrivateKey -or $cert.Subject -ne $publisher) {
        throw "Certificate must have a private key and its Subject must match $publisher."
    }
} else {
    if (-not (Test-Path -LiteralPath $Certificate)) { throw "PFX not found: $Certificate. Generate a development certificate first; see README." }
    $password = if (Test-Path -LiteralPath $PasswordFile) { (Get-Content -LiteralPath $PasswordFile -Raw).Trim() } else { 'password' }
    $securePassword = ConvertTo-SecureString $password -AsPlainText -Force
    $pfx = Get-PfxData -FilePath $Certificate -Password $securePassword
    $pfxCert = $pfx.EndEntityCertificates | Where-Object { $_.Subject -eq $publisher } | Select-Object -First 1
    if (-not $pfxCert) { throw "PFX certificate Subject must match $publisher." }
    $cert = Get-Item "Cert:\CurrentUser\My\$($pfxCert.Thumbprint)" -ErrorAction SilentlyContinue
    if (-not $cert -or -not $cert.HasPrivateKey) {
        $cert = Import-PfxCertificate -FilePath $Certificate -CertStoreLocation 'Cert:\CurrentUser\My' -Password $securePassword
        $cert = $cert | Where-Object { $_.Thumbprint -eq $pfxCert.Thumbprint } | Select-Object -First 1
    }
    if (-not $cert -or -not $cert.HasPrivateKey) { throw 'The PFX must contain a private key.' }
}
Export-Certificate -Cert $cert -FilePath (Join-Path $root 'miu-development.cer') -Force | Out-Null

& $msbuild (Join-Path $root 'package\package.wapproj') /restore /m /p:Configuration=Release /p:Platform=x64 /p:AppxBundle=Never /p:UapAppxPackageBuildMode=SideloadOnly /p:AppxPackageSigningEnabled=true "/p:PackageCertificateThumbprint=$($cert.Thumbprint)" "/p:AppxPackageDir=$output\" /verbosity:minimal
if ($LASTEXITCODE -ne 0) { throw "Package build failed (exit $LASTEXITCODE)." }
$version = $manifest.Package.Identity.Version
$appx = Get-ChildItem -Path $output -Recurse -File -Filter "*${version}*x64.appx" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $appx) { throw 'The generated x64 package was not found.' }
$msix = Join-Path $artifactOutput 'miu-development-x64.msix'
Copy-Item -LiteralPath $appx.FullName -Destination $msix -Force
Write-Host "Certificate: $(Join-Path $root 'miu-development.cer')"
Write-Host "Reuse the certificate with: -CertificateThumbprint $($cert.Thumbprint)"
Write-Host "MSIX: $msix"

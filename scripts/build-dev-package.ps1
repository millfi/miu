param(
    [string]$CertificateThumbprint
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$manifest = [xml](Get-Content -LiteralPath (Join-Path $root 'package\Package.appxmanifest') -Raw)
$publisher = $manifest.Package.Identity.Publisher
$output = Join-Path $root 'package\AppPackages\Development'
New-Item -ItemType Directory -Force -Path $output | Out-Null

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found. Install Visual Studio and Windows application packaging tools.' }

if ($CertificateThumbprint) {
    $cert = Get-Item "Cert:\CurrentUser\My\$CertificateThumbprint"
    if (-not $cert.HasPrivateKey -or $cert.Subject -ne $publisher) {
        throw "Certificate must have a private key and its Subject must match $publisher."
    }
} else {
    $passwordFile = Join-Path $root 'miu-development-password.txt'
    $pfxFile = Join-Path $root 'miu-development.pfx'
    if ((Test-Path $pfxFile) -or (Test-Path $passwordFile)) { throw 'Existing private key or password found. Use -CertificateThumbprint or move the existing files first.' }
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $publisher -CertStoreLocation 'Cert:\CurrentUser\My' -KeyExportPolicy Exportable -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -NotAfter (Get-Date).AddYears(2)
    $password = [guid]::NewGuid().ToString('N') + [guid]::NewGuid().ToString('N')
    $securePassword = ConvertTo-SecureString $password -AsPlainText -Force
    Export-PfxCertificate -Cert $cert -FilePath $pfxFile -Password $securePassword | Out-Null
    Set-Content -LiteralPath $passwordFile -Value $password -Encoding Ascii
}
Export-Certificate -Cert $cert -FilePath (Join-Path $root 'miu-development.cer') -Force | Out-Null

& $msbuild (Join-Path $root 'package\package.wapproj') /restore /m /p:Configuration=Release /p:Platform=x64 /p:AppxBundle=Never /p:UapAppxPackageBuildMode=SideloadOnly /p:AppxPackageSigningEnabled=true "/p:PackageCertificateThumbprint=$($cert.Thumbprint)" "/p:AppxPackageDir=$output\" /verbosity:minimal
if ($LASTEXITCODE -ne 0) { throw "Package build failed (exit $LASTEXITCODE)." }
$version = $manifest.Package.Identity.Version
$appx = Get-ChildItem -Path $output -Recurse -File -Filter "*${version}*x64.appx" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $appx) { throw 'The generated x64 package was not found.' }
$msix = Join-Path $output "miu_${version}_x64.msix"
Copy-Item -LiteralPath $appx.FullName -Destination $msix -Force
Write-Host "Certificate: $(Join-Path $root 'miu-development.cer')"
Write-Host "Reuse the certificate with: -CertificateThumbprint $($cert.Thumbprint)"
Write-Host "MSIX: $msix"

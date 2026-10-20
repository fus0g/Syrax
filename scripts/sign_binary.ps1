param(
    [string]$FilePath = "build\Syrax.exe"
)

if (-not (Test-Path $FilePath)) {
    Write-Warning "File not found: $FilePath"
    exit 0
}

$cert = Get-ChildItem Cert:\CurrentUser\TrustedPublisher -CodeSigningCert -ErrorAction SilentlyContinue | 
    Where-Object { $_.Subject -match 'SyraxLocalDev' } | 
    Select-Object -First 1

if ($cert) {
    $myCert = Get-Item "Cert:\CurrentUser\My\$($cert.Thumbprint)" -ErrorAction SilentlyContinue
    if ($myCert) { $cert = $myCert }
}

if (-not $cert) {
    $cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert -ErrorAction SilentlyContinue | 
        Where-Object { $_.Subject -match 'SyraxLocalDev' } | 
        Select-Object -First 1
}

if (-not $cert) {
    Write-Host "Creating local code signing certificate (SyraxLocalDev)..."
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=SyraxLocalDev' -CertStoreLocation 'Cert:\CurrentUser\My'
}

# Trust cert in CurrentUser TrustedPublisher
try {
    $tpStore = New-Object System.Security.Cryptography.X509Certificates.X509Store([System.Security.Cryptography.X509Certificates.StoreName]::TrustedPublisher, [System.Security.Cryptography.X509Certificates.StoreLocation]::CurrentUser)
    $tpStore.Open([System.Security.Cryptography.X509Certificates.OpenFlags]::ReadWrite)
    $tpStore.Add($cert)
    $tpStore.Close()
} catch {}

$result = Set-AuthenticodeSignature -FilePath $FilePath -Certificate $cert
Write-Host "Signed $FilePath with status: $($result.Status)"

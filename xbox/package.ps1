# package.ps1 <layout folder> <out.msix> <version>: icons (our own drawings), manifest version, pack, sign
param($L, $Out, $Ver); $ErrorActionPreference = 'Stop'; $kit = $env:WINKIT_BIN; Add-Type -AssemblyName System.Drawing; New-Item -ItemType Directory -Force "$L\Assets" | Out-Null
Copy-Item "$PSScriptRoot\assets\*.png" "$L\Assets" -Force   # own tile pictures
$f = "$L\AppxManifest.xml"; (Get-Content $f -Raw) -replace '(<Identity[^>]* Version=")[^"]+', "`${1}$Ver" | Set-Content $f -Encoding utf8
$o = & "$kit\makeappx.exe" pack /o /h SHA256 /d $L /p $Out; if ($LASTEXITCODE) { $o | Select-Object -Last 8; throw 'makeappx error' }
$cert = Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq 'CN=HomeDev' -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } | Select-Object -First 1; if (-not $cert) { $cert = New-SelfSignedCertificate -Type Custom -Subject 'CN=HomeDev' -KeyUsage DigitalSignature -FriendlyName 'Xbox Dev Mode test signing' -CertStoreLocation Cert:\CurrentUser\My -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}') }
& "$kit\signtool.exe" sign /q /fd SHA256 /sha1 $cert.Thumbprint $Out; if ($LASTEXITCODE) { throw 'signing error' }; "$Out $Ver"

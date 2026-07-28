# Release platform

## Güven zinciri

0.6 yayın paketi `release-manifest.json`, detached
`release-manifest.sig` ve `payload/` ağacından oluşur. Manifest'in exact UTF-8
byte'ları RSA-SHA256-PKCS1 ile imzalanır. Üretim anahtarı en az 3072 bit olmalıdır.

Private key pakete, kaynak depoya veya canlı kuruluma kopyalanmaz. Kurulumda
güvenilen public key ayrı `TrustedPublicKeyPath` parametresiyle verilir. Verifier
önce imzayı, ardından trusted key fingerprint'ini, şemayı, kanal ve uyumluluk
sözleşmesini, son olarak her payload dosyasının boyut ve SHA-256 değerini denetler.
Manifest'te olmayan payload dosyası da paketi geçersiz yapar.

## Kanal ve uyumluluk

`release/compatibility.json`, stable ve canary satırlarını ayrı tutar. Her satır:

- yayın major/minor sınırını,
- protocol sürümünü,
- eşleşen client/component aralığını,
- desteklenen GTA ve SA-MP profillerini,
- open.mp server aralığını

tanımlar. Paket üreticisi seçilen sürüm ile kanal satırı uyuşmuyorsa manifest
oluşturmaz. Verifier ayrıca manifest içindeki client ve component sürümlerinin
yayın sürümüyle, protocol değerlerinin de birbiriyle aynı olmasını zorunlu kılar.

## Yerel anahtar ve paket üretimi

Anahtar yalnız güvenli, yayın deposu dışında bir dizinde oluşturulmalıdır:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/New-OpenMPPlusSigningKey.ps1 `
  -PrivateKeyPath C:\secure\openmp-plus-private.xml `
  -PublicKeyPath C:\secure\openmp-plus-public.xml
```

Win32 çıktılarından canary paketi:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/New-OpenMPPlusRelease.ps1 `
  -ClientBinaryPath out/build/windows-x86/dist/client/Release/openmp-plus.asi `
  -ClientAssetRoot out/build/windows-x86/dist/client/Release/openmp-plus `
  -ServerComponentPath out/build/windows-x86/dist/server/components/Release/openmp-plus.dll `
  -PawnArtifactPath out/foundation-0.6.0.amx `
  -OutputRoot out/releases `
  -Version 0.6.0 `
  -Channel canary `
  -PrivateKeyPath C:\secure\openmp-plus-private.xml `
  -BuildId <git-commit>
```

Aynı kanal/sürüm kökü ikinci kez yazılmaz. Yeni build yeni sürüm veya build
politikasıyla ayrı bir yayın olarak üretilmelidir.

## Source, storage ve live kapısı

`Test-OpenMPPlusRelease.ps1` her zaman imza ile storage payload hash'lerini
doğrular. Build çıktıları verildiğinde source, kurulum kökleri verildiğinde live
katmanı aynı manifest hash'lerine bağlanır:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Test-OpenMPPlusRelease.ps1 `
  -ReleaseRoot out/releases/canary/0.6.0 `
  -TrustedPublicKeyPath C:\secure\openmp-plus-public.xml `
  -ExpectedChannel canary `
  -ClientBinaryPath out/build/windows-x86/dist/client/Release/openmp-plus.asi `
  -ClientAssetRoot out/build/windows-x86/dist/client/Release/openmp-plus `
  -ServerComponentPath out/build/windows-x86/dist/server/components/Release/openmp-plus.dll `
  -PawnArtifactPath out/foundation-0.6.0.amx `
  -LiveClientRoot "C:\Games\GTA San Andreas" `
  -LiveServerRoot C:\openmp-server
```

Bu kapı `Signature`, `StorageHashes`, `SourceHashes` ve `LiveHashes` alanlarının
tamamını `valid` üretmeden yayın tamamlanmış sayılmaz.

## Transactional kurulum ve rollback

Installer paketi değiştirmeden önce bütünüyle doğrular. Her client/server kökünde
`.openmp-plus-update/<releaseId>/stage` ve `backup` dizinlerini aynı volume üzerinde
hazırlar. Mevcut dosya backup'a, doğrulanmış staged dosya canlı hedefe taşınır.
Herhangi bir apply ya da son-hash hatasında uygulanmış kayıtlar ters sırada geri
alınır ve işlem `rolled-back` olarak günlüğe yazılır.

```powershell
$install = powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Install-OpenMPPlusRelease.ps1 `
  -ReleaseRoot out/releases/canary/0.6.0 `
  -TrustedPublicKeyPath C:\secure\openmp-plus-public.xml `
  -ClientRoot "C:\Games\GTA San Andreas" `
  -ServerRoot C:\openmp-server `
  -ExpectedChannel canary
```

Client oyunu ve open.mp server component'i dosyaları kilitlememesi için kurulum
öncesi kapatılmalıdır. Commit edilmiş bir işlemi geri almak için installer
çıktısındaki `TransactionPath` kullanılır:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Restore-OpenMPPlusRelease.ps1 `
  -TransactionPath <transaction.json> `
  -ClientRoot "C:\Games\GTA San Andreas" `
  -ServerRoot C:\openmp-server
```

Restore, günlükte kayıtlı köklerle komut satırındaki kökleri birebir eşleştirir;
scope ve göreli yolları yeniden kök-sınır kontrolünden geçirir.

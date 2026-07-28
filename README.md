# OpenMP+

OpenMP+, open.mp sunucularının GTA: San Andreas istemcisinde güvenli ve
sürümlenebilir native yetenekler kullanabilmesi için sıfırdan geliştirilen bir
istemci uzantı platformudur.

Proje eski bir kod tabanının devamı değildir. Transport, oturum, input
sahipliği, modül yaşam döngüsü ve yayın zinciri birbirinden ayrılmış katmanlar
olarak tasarlanır.

## İlk temel

Bu başlangıç sürümü şunları içerir:

- Sınır kontrollü ve little-endian protokol codec'i
- HELLO, WELCOME, PING, PONG ve ERROR mesajları
- Session ve tekrar oynatma koruması
- Süreli ve öncelikli merkezi input lease sistemi
- Başlatma hatasında geri sarma yapan modül yaşam döngüsü
- Ağır işlem yapmayan Win32 ASI giriş noktası
- RPC 221 kullanan open.mp component başlangıcı
- `OMPPlus_GetProtocolVersion` ve `OMPPlus_IsReady` Pawn native'leri
- Harici test framework'ü gerektirmeyen otomatik testler

## Derleme

Gereksinimler:

- CMake 3.25 veya üzeri
- Visual Studio 2022 C++ araçları
- Win32 toolchain

```powershell
cmake --preset windows-x86
cmake --build --preset windows-x86-debug
ctest --preset windows-x86-debug
```

Release çıktıları:

```text
out/build/windows-x86/dist/client/Release/openmp-plus.asi
out/build/windows-x86/dist/client/Release/openmp-plus/
out/build/windows-x86/dist/server/components/Release/openmp-plus.dll
```

İstemci dağıtımı, ASI ile aynı dizindeki `openmp-plus/` UI asset ve lisans
klasörünü birlikte gerektirir.

## Tasarım kuralları

1. İstemci güvenilir kabul edilmez.
2. Gameplay kararları sunucuda doğrulanır.
3. Her input blokajının sahibi ve kesin bitiş süresi vardır.
4. Passive overlay'ler oyun kontrollerini engellemez.
5. Protokol değişiklikleri sürümlenir ve test edilir.
6. Ağ ve render hook'ları feature modüllerinden ayrılır.
7. Bir yayın, source, launcher ve canlı kurulum hash'leri eşleşmeden tamamlanmış
   sayılmaz.

Mimari ayrıntıları için [docs/architecture.md](docs/architecture.md) dosyasına
bakın. İstemci bağlantı matrisi ve güvenlik sınırları
[docs/client-transport.md](docs/client-transport.md) içinde, target güven modeli
[docs/target-interaction.md](docs/target-interaction.md) içinde, UI render yaşam
döngüsü [docs/ui-runtime.md](docs/ui-runtime.md) içinde, server-owned document
güven modeli [docs/server-authoritative-ui.md](docs/server-authoritative-ui.md)
içinde, imzalı yayın ve rollback zinciri
[docs/release-platform.md](docs/release-platform.md) içinde, milestone planı
[ROADMAP.md](ROADMAP.md) içinde tutulur.

## Mevcut aşama

`0.6.0-release`: GTA SA 1.0 US cihazına bağlanan D3D9 frame/reset backend'i üzerinde
gerçek RmlUi Core context'i, FreeType font motoru, kök-sınırlı asset katmanı,
yükleme/menü durumlarında fail-closed görünürlük kapısı ve server-owned target
snapshot'ını kullanan RmlUi data model binding'i. Modal seçenek event'leri
sınırlı render-to-worker kuyruğunda yeniden doğrulanarak server'a gönderilir.
Modal açıkken GTA pad/keyboard/mouse state'i frame sonunda nötrlenir ve oyunun
cursor merkezleme çağrısı engellenir; böylece tıklama kamerayı veya karakteri
hareket ettirmez. ESC yalnızca modalı kapatır, hareket tuşları modalı kapatmaz.
SA-MP 0.3.DL-R1 imzası doğrulandığında modal cursor, SA-MP
`CGame::SetCursorMode` yaşam döngüsüyle açılıp kapatılır. Böylece Direct3D cursor,
kamera kilidi ve oyun input'u SA-MP'nin kendi chat/dialog mekanizmasıyla aynı
yoldan geri bırakılır. Desteklenmeyen profiller güvenli Win32/D3D fallback'ini
kullanır.

İstemci kabuğundaki sabit UI metinleri Türkçe ve İngilizce kataloglardan seçilir.
`OPENMP_PLUS_LOCALE=tr` veya `OPENMP_PLUS_LOCALE=en` süreç düzeyinde açık bir
tercih sağlar; değişken yoksa Windows kullanıcı dili okunur, desteklenmeyen
diller İngilizceye düşer. Sunucudan gelen target başlığı ve seçenek metinleri
server-owned kalır ve istemcide çevrilmez.

Geliştirici RmlUi debugger'ı normal oyuncu oturumlarında yüklenmez.
`OPENMP_PLUS_UI_DEBUGGER=1` ile başlatılan launcher/oyun sürecinde debugger
hazırlanır ve oyun içinde `F10` ile açılıp kapatılır. Açıkken target modalıyla aynı
cursor ve GTA input izolasyonunu kullanır; UI görünürlük kapısı kapanınca otomatik
gizlenir.

Server-authoritative document registry; süreli document session, izinli
action/slot sözleşmesi, sınırlı render-to-worker event kuyruğu ve Pawn callback
kapısını birlikte uygular. `/ompstorage` örneğinde istemci yalnız server'ın açtığı
belgedeki etkin action ile ona bağlı slotu gönderebilir. Yanlış session, document,
action, slot, timeout veya payload callback üretilmeden reddedilir.

Release platformu; en az RSA-3072 trusted key ile imzalı manifest, immutable
stable/canary kanalları, component/client uyumluluk matrisi, transactional
stage/backup kurulumu, otomatik ve manuel rollback ile source-storage-live
SHA-256 kapısını uygular. Private key hiçbir pakete eklenmez.

Sıradaki aşama 1.0 kararlı API ve tam entegrasyon paketidir.

Minimal Pawn kullanımı:

```pawn
#include <open.mp>
#include <openmp_plus>

public OnPlayerOpenMPPlusReady(playerid)
{
    printf("OpenMP+ ready for player %d.", playerid);
    return 1;
}
```

## Lisans

MIT

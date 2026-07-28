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
out/build/windows-x86/dist/server/components/Release/openmp-plus.dll
```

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
[docs/client-transport.md](docs/client-transport.md) içinde, milestone planı
[ROADMAP.md](ROADMAP.md) içinde tutulur.

## Mevcut aşama

`0.2.0-client-transport`: ASI otomatik bootstrap, mevcut oyun bağlantısına
RakClient RPC adaptörü, session handshake, reconnect, heartbeat, rate limit ve
kalıcı ağ tanılaması.

Sıradaki dikey dilim, sunucudan açılan ve session doğrulamasıyla geri dönen
küçük bir target interaction akışıdır.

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

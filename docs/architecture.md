# OpenMP+ mimarisi

## Güven sınırı

İstemci, yalnızca oyuncu girdisi ve görsel dünya hakkında öneri üretir.
Component transport ve session bütünlüğünü korur. Gamemode ise sahiplik,
mesafe, ekonomi, collision ve gameplay kurallarını yeniden doğrular.

```text
Pawn / Gamemode
      |
Pawn binding
      |
open.mp component
      |
Versioned RPC envelope
      |
Win32 client core
      |
Game adapter + input + render + feature modules
```

## Katmanlar

### Protocol

Platformdan bağımsız byte codec'i sağlar. Kod:

- Native struct belleğini doğrudan ağa yazmaz.
- Bütün integer alanlarını açıkça little-endian kodlar.
- Header ve payload boyutlarını doğrular.
- Bilinmeyen mesajları güvenli biçimde reddeder.
- Session, sequence ve request kimliklerini taşır.

### Core

GTA veya open.mp başlıklarına bağımlı olmayan servisler:

- Session registry
- Replay kontrolü
- Input lease manager
- Module runtime

Bu katman normal bir test executable'ında çalışabilir.

### Client

ASI giriş noktası yalnızca modül kimliğini kaydeder ve thread callback'lerini
kapatır. Hook, ağ ve render başlangıcı daha sonra açık bir bootstrap aşamasında
yapılacaktır. DllMain içinde dosya erişimi, ağ bağlantısı veya ağır başlatma
yapılmaz.

### Server component

Component open.mp'nin component ve network yüzeylerine bağlanır. İlk transport
RPC'si 221'dir. HELLO mesajını kabul eder, server-owned session üretir ve
WELCOME cevabı gönderir. Sonraki mesajlarda session ile artan sequence
doğrulanır.

### Pawn binding

İlk native yüzeyi bilinçli olarak küçüktür:

```pawn
native OMPPlus_GetProtocolVersion();
native bool:OMPPlus_IsReady(playerid);
```

Protokol ve session davranışı stabil olmadan geniş gameplay API'si eklenmez.

## Input modeli

Input engelleme global boolean değildir. Her talep:

- owner
- mode
- resource mask
- priority
- timeout

taşır. Lease zaman aşımına uğrarsa otomatik olarak temizlenir. Passive
overlay'ler game-controls kaynağını talep etmez.

## Sıradaki aşamalar

1. Gerçek istemci transport adapter'ı
2. Target interaction dikey dilimi
3. RmlUi render ve data model katmanı
4. Pawn tarafında server-authoritative UI session'ları
5. Signed manifest ve rollback destekli yayın zinciri

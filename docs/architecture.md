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

ASI giriş noktası modül kimliğini kaydeder, thread callback'lerini kapatır ve
ertelenmiş bootstrap worker'ını sıraya alır. Profil çözümleme, dosya günlüğü ve
RPC kaydı loader lock dışında yapılır. Client transport ayrı socket açmaz;
oyunun mevcut RakClient nesline bağlanır.

Bağlantı durum makinesi, platforma bağımlı adaptörden ayrıdır. Bu sayede
handshake, reconnect, heartbeat ve yüz döngülük session temizleme davranışı
normal test executable'ında doğrulanır.

D3D9 render backend'i de ayrı bir runtime modülüdür. GTA cihazı hazır olana kadar
bekler; render thread'inde frame callback'i, device-lost ve device-reset olayları
üretir. Feature ve UI katmanları D3D9 hook adreslerini bilmez. Her render callback'i
öncesinde alınan state block sonrasında geri uygulanır.

RmlUi modülü backend callback yüzeyini tüketir; kendi hook'unu kurmaz. RmlUi Core
ve FreeType istemciye statik bağlanır. RML, RCSS ve font dosyaları ASI yanındaki
`openmp-plus/ui` kökünden bir `AssetStore` üzerinden okunur. Mutlak, üst-dizine
çıkan veya bozuk resource yolları dosya sistemine ulaşmadan reddedilir.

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

## Target modeli

Component target seçeneklerinin ve süresinin sahibidir. Her yayın rastgele
context kimliği alır; istemciden dönen seçim session sequence, context, target,
option ve timeout üzerinden doğrulanır. Başarılı seçim context'i tüketir.

İstemcide passive prompt ile modal menü ayrı durumlardır. Yalnızca modal durum
süreli input lease alır. Movement, chat, focus, ESC, timeout, disconnect ve
shutdown aynı merkezi kapanış yolundan lease'i bırakır.

## Sıradaki aşamalar

1. RmlUi data model ve event bridge katmanı
2. Pawn tarafında server-authoritative UI session'ları
3. Signed manifest ve rollback destekli yayın zinciri

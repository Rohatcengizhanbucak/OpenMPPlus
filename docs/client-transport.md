# OpenMP+ istemci taşıma katmanı

## Bağlantı modeli

OpenMP+ ayrı bir ağ soketi açmaz. ASI, oyunun yüklediği `samp.dll` içindeki mevcut
RakClient nesnesini çözümler ve RPC 221'i bu bağlantıya kaydeder. Böylece oyun
sunucusuna ait bağlantı, şifreleme, sıralama ve kopma yaşam döngüsü tek yerde
kalır.

İstemci durumları:

```text
waiting_for_transport -> handshaking -> ready
          ^                  |            |
          +------------------+------------+
             disconnect veya timeout
```

- `HELLO`, transport nesli başına yalnızca mevcut oyun bağlantısından gönderilir.
- `WELCOME`, sunucunun ürettiği session kimliğini ve heartbeat aralığını taşır.
- `PING/PONG`, artan sequence numarasıyla oturumu canlı tutar.
- Üç heartbeat boyunca cevap alınmazsa socket açılmaz; aynı oyun bağlantısı
  üzerinde yeni handshake başlatılır.
- RakClient nesnesi veya bağlantı nesli değiştiğinde eski session tamamen
  temizlenir.

## Destek matrisi

Profil seçimi, güvenilir olmayan dosya sürüm metni yerine PE giriş noktasıyla
yapılır.

| İstemci profili | PE giriş noktası | samp info | RakClient alanı | Chat input |
| --- | ---: | ---: | ---: | ---: |
| SA-MP 0.3.7-R1 | `0x31DF13` | `0x21A0F8` | `0x3C9` | `0x21A0E8` |
| SA-MP 0.3.7-R3-1 | `0x0CC4D0` | `0x26E8DC` | `0x2C` | `0x26E8CC` |
| SA-MP 0.3.7-R4 | `0x0CBCB0` | `0x26EA0C` | `0x2C` | `0x26E9FC` |
| SA-MP 0.3.DL-R1 | `0x0FDB60` | `0x2ACA24` | `0x2C` | `0x2ACA14` |

28 RakClient vtable girdisinin tamamı okunabilir ve çalıştırılabilir bellek
olarak doğrulanmadan RPC kaydı veya gönderimi yapılmaz. Bilinmeyen profilde ASI
yüklenmeye devam eder fakat ağ katmanı pasif kalır.

Vtable slot 25 raw-data, slot 26 BitStream overload'udur. Transport gönderimde
slot 26'yı, frame belleğini sahiplenmeyen ABI-uyumlu bir BitStream görünümüyle
kullanır. Ham frame işaretçisini BitStream slotuna vermek, ilk Hello paketinde
`samp.dll + 0x1FAC9` adresinde null veri işaretçisi okunmasına yol açar.

28 Temmuz 2026 tarihinde bu makinedeki kurulum `0x0FDB60` giriş noktasıyla
`SA-MP 0.3.DL-R1` profiline eşleşmiştir. Transport katmanı GTA executable içi
adres kullanmaz; bu aşamadaki gereksinim 32-bit oyun süreci ve çalışan bir ASI
yükleyicisidir.

## Kötüye kullanım sınırları

İstemci, `HELLO` ve `PING` için ayrı hız kovaları uygular. Component ayrıca
oyuncu ve mesaj türü başına bağımsız sınır uygular:

- `HELLO`: 10 saniyede en fazla 4
- `PING`: 10 saniyede en fazla 12
- Geçerli session boşta kalma süresi: 15 saniye
- Tek tick içinde işlenen istemci kuyruğu: en fazla 64 frame
- İstemci giriş kuyruğu: en fazla 128 frame

Sunucu, istemci tarafındaki sınıra güvenmez; kendi sınırını her zaman uygular.

## Tanılama

İstemci günlüğü:

```text
%LOCALAPPDATA%\OpenMPPlus\client.log
```

Günlük; seçilen profil, RPC kaydı, bağlantı durum geçişleri, handshake,
reconnect, gönderilen/alınan/reddedilen frame sayaçlarını içerir. Kaynak ve
canlı ASI dosyaları aynı SHA-256 değerine sahip olmadan kurulum tamamlanmış
sayılmaz.

## Otomatik doğrulama

Test paketi şunları kapsar:

- Dört profil için adres tablosu
- HELLO/WELCOME/PING/PONG akışı
- Heartbeat timeout sonrası aynı transport üzerinde yeniden handshake
- Yüz ardışık connect/disconnect döngüsünde session temizliği
- Mesaj türüne göre hız sınırı
- ASI yükleme, export çağrıları, kontrollü durdurma ve unload

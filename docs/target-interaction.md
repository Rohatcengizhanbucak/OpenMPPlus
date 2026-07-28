# OpenMP+ target interaction

## Güven modeli

Target menüsü istemcinin ürettiği serbest bir işlem listesi değildir. Component
her yayın için rastgele bir `contextId` üretir ve şu alanları saklar:

- oyuncu
- context ve target kimliği
- kesin sona erme zamanı
- etkin ve devre dışı seçenekler
- yayınlanma durumu

İstemci seçim yaparken yalnızca `contextId + targetId + optionId` gönderir.
Component callback çağırmadan önce session sequence değerini, context kimliğini,
target kimliğini, süreyi ve option durumunu yeniden doğrular. Başarılı seçim
context'i tek kullanımlık olarak tüketir.

Aynı target yeniden yayınlandığında yeni bir context kimliği üretilir. Önceki
paketten kalan seçim bu nedenle aynı `targetId` kullanılsa bile reddedilir.

## İstemci durumları

```text
passive prompt
      |
      | ALT
      v
modal menu ---- ESC / movement ----> cleared
      |
      +---- chat / focus loss -----> passive prompt
      |
      +---- valid selection -------> cleared
```

Passive prompt input lease almaz ve oyun kontrollerini engellemez. Modal menü
keyboard, mouse ve game-controls kaynaklarını 650 milisaniyelik yenilenen lease
ile alır. Movement, ESC, sağ tık, focus kaybı, chat açılması, context süresinin
dolması, disconnect ve runtime kapanışı lease'i bırakır.

`OMPPLUS_TARGET_FLAG_DIRECT_SELECT` kullanılırsa ALT ilk etkin seçeneği doğrudan
gönderir; modal lease oluşmaz. Bu yol 0.3 sürümünde render katmanından bağımsız
uçtan uca test edilebilir. 0.4.4 itibarıyla D3D9/RmlUi görsel prompt ve salt-okunur
menü aynı durum makinesinin thread-safe snapshot'ını `openmp_plus` data model'i
üzerinden kullanır. UI event callback'leri sonraki Event Bridge adımında bağlanır.

## Pawn yüzeyi

```pawn
native bool:OMPPlus_TargetBegin(playerid, targetid, const title[],
    ttl_ms = 1000, flags = 0);
native bool:OMPPlus_TargetAddOption(playerid, targetid, optionid,
    const label[], bool:enabled = true);
native bool:OMPPlus_TargetCommit(playerid, targetid);
native bool:OMPPlus_TargetClear(playerid);

forward OnPlayerOpenMPPlusTargetMode(playerid, targetid, bool:opened);
forward OnPlayerOpenMPPlusTargetSelect(playerid, targetid, optionid);
```

Sınırlar:

- En fazla 8 seçenek
- Başlık en fazla 48 byte
- Option etiketi en fazla 48 byte
- Context ömrü en fazla 5000 milisaniye
- Yinelenen veya sıfır option kimliği reddedilir

Çalışan doğrudan seçim örneği `examples/foundation.pwn` içindedir.

## Protokol mesajları

| Mesaj | Yön | Amaç |
| --- | --- | --- |
| `TARGET_CONTEXT` | server -> client | Süreli context ve option listesi |
| `TARGET_CLEAR` | server -> client | Yalnızca eşleşen context'i kapatma |
| `TARGET_MODE` | client -> server | Modal menü açılma/kapanma bildirimi |
| `TARGET_SELECT` | client -> server | Doğrulanacak option seçimi |

Server uygulama frame'leri kendi artan sequence alanını kullanır. PING/PONG
sequence alanı bundan bağımsız değerlendirilir.

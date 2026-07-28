# Server-authoritative UI

## Güven modeli

OpenMP+ UI belgeleri istemciden gelen RML veya dosya yolu çalıştırmaz. Sunucu yalnız
tipli bir veri modeli yollar: document kimliği, süre, slotlar ve izinli aksiyonlar.
İstemci bu modeli paketli `foundation.rml` şablonunda gösterir.

Her yayın için tahmin edilemeyen, sıfır olmayan bir `documentSessionId` üretilir.
İstemcinin gönderdiği her aksiyon şu sırayla doğrulanır:

1. transport session ve artan sequence,
2. oyuncu için yayınlanmış document session,
3. document kimliği ve süre sonu,
4. izinli ve etkin action kimliği,
5. action ile birebir eşleşen, etkin slot,
6. action payload izni ve 64 byte sınırı.

Kontrollerden biri başarısızsa `OnPlayerOpenMPPlusDocumentAction` çağrılmaz.
`CLOSE_ON_SUCCESS` aksiyonu kabul edildiğinde registry kaydı callback'ten önce
tüketilir; aynı paket tekrar kullanılamaz.

## Protokol

- `UI_DOCUMENT_OPEN` (`20`): server -> client
- `UI_DOCUMENT_CLOSE` (`21`): iki yönlü kapanış
- `UI_DOCUMENT_ACTION` (`22`): client -> server

Bir document en fazla 16 slot ve 8 action içerir. Başlık, label, value ve payload
alanlarının tümü codec katmanında byte sınırına tabidir. Decoder eksik, fazla,
tekrarlı veya bilinmeyen alan kombinasyonlarını reddeder.

## Pawn API

```pawn
native bool:OMPPlus_DocumentBegin(playerid, documentid, const title[],
    ttl_ms = 30000);
native bool:OMPPlus_DocumentAddSlot(playerid, documentid, slotid,
    const label[], const value[], bool:enabled = true);
native bool:OMPPlus_DocumentAddAction(playerid, documentid, actionid,
    slotid, const label[], bool:enabled = true, flags = 0);
native bool:OMPPlus_DocumentCommit(playerid, documentid);
native bool:OMPPlus_DocumentClose(playerid);

forward OnPlayerOpenMPPlusDocumentAction(playerid, documentid, actionid,
    slotid, const payload[]);
```

Action flag'leri:

- `OMPPLUS_UI_ACTION_CLOSE_ON_SUCCESS`
- `OMPPLUS_UI_ACTION_ALLOW_PAYLOAD`

Slot `0`, belirli bir slota bağlı olmayan Close/Confirm gibi document-geneli
aksiyonlar içindir. Sıfırdan farklı action slot'u daha önce aynı document'e
eklenmiş olmalıdır.

## Storage örneği

`examples/foundation.pwn` içindeki `/ompstorage` komutu iki slotlu bir storage
belgesi açar. Etkin `Take water` aksiyonu yalnız water slot kimliğiyle kabul
edilir. Kilitli slot ve ona bağlı action hem istemcide pasiftir hem de registry
tarafından reddedilir. `Close` action'u slot `0` ve `CLOSE_ON_SUCCESS` kullanır.

## İstemci event köprüsü

RmlUi callback'i network nesnesine doğrudan dokunmaz. Render thread yalnız
document session, document, action ve server-owned slot kimliklerini 16 öğelik
sınırlı kuyruğa yazar. Transport worker güncel snapshot ve süreyi yeniden
doğrular; yalnız hâlâ izinli event wire paketine çevrilir.

ESC ve sağ tık document'i kapatıp sunucuya aynı session kimliğiyle close gönderir.
Chat veya focus kaybında document kaybolmaz fakat modal input lease bırakılır;
normal gameplay odağı dönünce lease yeniden alınır. Timeout, disconnect ve runtime
stop yolları da aynı merkezi temizleme yolunu kullanır.

## Test kapsamı

- protocol round-trip,
- her byte sınırında truncation corpus'u,
- trailing byte ve sahte payload length,
- maksimumdan büyük payload,
- yayınlanmamış veya yanlış session/document,
- bilinmeyen ve devre dışı action,
- yanlış ve devre dışı slot,
- izinsiz payload,
- süre sonu,
- consumed action replay,
- istemci stale event ve input lease temizliği.

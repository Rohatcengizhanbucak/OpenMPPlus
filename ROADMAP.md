# OpenMP+ yol haritası

## 0.1 — Foundation

- [x] CMake tabanlı Win32 build
- [x] Sürümlü binary frame
- [x] HELLO/WELCOME/PING/PONG akışı
- [x] Server-owned session
- [x] Sequence ve replay kontrolü
- [x] Timeout'lu input lease sistemi
- [x] Modül yaşam döngüsü ve rollback
- [x] Minimal ASI ve open.mp component
- [x] Pawn readiness API'si
- [x] Otomatik testler

Çıkış kapısı: Debug ve Release build, core testleri ve gerçek open.mp component
yükleme testi başarılı olmalıdır.

## 0.2 — Client transport

- [x] Desteklenen GTA/open.mp sürüm matrisi
- [x] Game adapter ve adres çözümleme
- [x] Mevcut oyun bağlantısına RPC adapter'ı
- [x] Reconnect ve heartbeat
- [x] Paket başına rate limit
- [x] Network diagnostics

Çıkış kapısı: Yüz ardışık connect/disconnect döngüsünde stale session veya
ikinci ağ bağlantısı oluşmamalıdır.

Doğrulama: Durum makinesi yüz ardışık döngü testinden geçer. Win32 adaptörü
ayrı socket açmaz ve yalnızca oyunun mevcut RakClient nesline bağlanır.

## 0.3 — Target vertical slice

- [x] Server-owned target context
- [x] Süreli option listesi
- [x] Prompt ve modal menu ayrımı
- [x] Modal input, chat, focus ve ESC davranışları
- [x] Pawn callback
- [x] Bozuk/stale selection testleri

Çıkış kapısı: Hiçbir kapanış yolunda keyboard, mouse veya game-controls lease'i
takılı kalmamalıdır.

Doğrulama: Direct-select uçtan uca çalışır. Modal durum makinesi chat, focus, ESC,
sağ tık, timeout, disconnect ve shutdown testlerinde bütün lease'leri bırakır.
Görsel menü 0.4 render katmanında bu snapshot üzerine kurulacaktır.

0.3.2 düzeltmesi: SA-MP RakClient vtable içindeki raw-data ve BitStream RPC
overload sırası gerçek istemci ABI düzeniyle eşleştirildi; gönderim sahiplik
almayan ABI-uyumlu BitStream görünümüne geçirildi. Ham frame'in BitStream gibi
yorumlanması ilk HELLO paketinde `samp.dll + 0x1FAC9` çökmesine yol açıyordu.

## 0.4 — UI runtime

- [x] D3D9 render backend
- [x] RmlUi context ve asset katmanı
- [x] Data model binding
- [x] Event bridge
- [x] Modal input ownership ve GTA kontrol izolasyonu
- [x] DPI ve safe-zone ölçekleme
- [x] Localization
- [x] Geliştirme debugger'ı

Çıkış kapısı: Aynı runtime passive HUD, toast ve modal document üretebilmelidir.

D3D9 backend GTA SA 1.0 US cihazını bekler; cihaz nesnesinin vtable kopyasında
`Reset`, `Present` ve `EndScene` çağrılarını yakalar. Render callback'leri oyun
state block'u ile yalıtılır, device-lost/reset bildirimleri aynı yaşam döngüsünden
geçer ve modül kapanırken yalnızca hâlâ kendisine ait hook'u geri yükler.

RmlUi Core ve FreeType sabit commit'lerden statik bağlanır. İlk oyun frame'inde
tek context oluşturulur; paketli RML, RCSS ve font dosyaları yalnızca ASI
yanındaki `openmp-plus/ui` kökünden okunur. Yol çözümleyici mutlak yolları,
üst-dizin geçişlerini ve bozuk girdileri reddeder. Pasif foundation document,
aynı D3D9 state-block sözleşmesi içinde update/render edilir.

0.4.2 düzeltmesi: Gameplay'in `2048x1024` ara render target'ı UI çiziminden
çıkarıldı. RmlUi yalnız implicit swap-chain backbuffer'ı `1920x1080` aktifken
çizilir; böylece gameplay ve ESC görünümünde overlay tek kopya kalır.

0.4.3 düzeltmesi: Passive RmlUi document artık transport `ready` olmadan, oyuncu
dünyası/HUD hazır değilken veya GTA ana menü, pause ya da front-end menüsündeyken
gösterilmez. ESC ile pause açıldığında document gizlenir, oyuna dönünce yeniden
gösterilir; GTA durum belleği okunamazsa görünürlük güvenli biçimde kapalı kalır.

0.4.4 ilerlemesi: Server-owned `TargetController::Snapshot`, transport worker'dan
render thread'ine kilitli bir snapshot köprüsüyle taşınır. RmlUi `openmp_plus`
data model'i runtime durumu, target/context kimlikleri, başlık, prompt/menu durumu
ve seçenek dizisini bağlar. `foundation.rml` artık bu veriden passive prompt ve
salt-okunur modal seçenek görünümü üretir; aksiyon event'leri bir sonraki Event
Bridge maddesinin kapsamındadır.

0.4.5 ilerlemesi: RmlUi `target_select` callback'i render thread'inde controller
veya network nesnesine dokunmaz; kimlikleri en fazla 16 öğelik bir komut kuyruğuna
yazar. Transport worker menünün hâlâ açık olduğunu, context/target kimliklerini ve
option durumunu kendi güncel snapshot'ından yeniden doğrular; yalnız geçerli seçim
`TARGET_SELECT` paketine dönüşür. Modal açılışta Win32 fare konumu RmlUi context'ine
aktarılır, cursor görünür ve serbest hâle getirilir; kapanış, focus/ESC, visibility
ve shutdown yolları cursor/clip durumunu geri yükler.

Canlı doğrulama: GTA SA 1.0 US oturumunda `/omptarget` ile yayınlanan context
ALT ile modal duruma geçti. Sol tık RmlUi tarafından `option=1` olarak kuyruğa
alındı, transport worker aynı context/target/option üçlüsünü kabul etti ve server
seçimi tükettikten sonra `TARGET_CLEAR` döndürdü. Menü kapanışında modal cursor
durumu ve input lease'i aynı frame zincirinde bırakıldı.

0.4.6 düzeltmesi: Modal görünürken GTA SA 1.0 US `CPad::UpdatePads` çıkışındaki
pad, keyboard ve mouse state'i nötrlenir; kapanıştan sonra dört frame geçiş
temizliği uygulanır. ESC, ALT ve fare tuşları fiziksel olarak bırakılmadan bu
geçiş başlamaz. GTA executable içindeki `SetCursorPos` import'u yalnız modal
ömrü boyunca korunur, bu nedenle oyun cursor'u merkeze çekemez ve tıklama kameraya
gitmez. ESC ham input'ta target controller tarafından tüketilirken nötrlenen oyun
state'i pause menüsüne ulaşmaz. WASD/hareket tuşları artık modal context'i kapatmaz;
örnek target süresi 30 saniyeye çıkarılmıştır.

0.4.7 düzeltmesi: Modal kapanışında yalnız runtime'ın yaptığı `ShowCursor`
artışlarını geri almak yeterli değildi; oyun veya başka bir mod sayaç değerini
modal ömründe değiştirdiğinde Win32 cursor'u görünür kalabiliyordu. Kapanışa
foreground GTA penceresinde cursor sayacını gizli değere indirme, cursor'u client
merkezine taşıma, null cursor uygulama ve önceki clip alanını geri yükleme
eklendi. Bu sürüm Win32 sahipliğini temizledi, ancak sonraki canlı test SA-MP'nin
ayrı Direct3D cursor modunun açık kalabildiğini ortaya çıkardı.

0.4.8 düzeltmesi: Canlı test 0.4.7'nin Win32 cursor sayacını kapatmasına rağmen
SA-MP'nin Direct3D cursor modunun açık kalabildiğini gösterdi. DL-R1 için giriş
noktası, `CGame` referansı ve `SetCursorMode` prologue imzası doğrulanan bir
cursor bridge eklendi. Target modalı yalnız SA-MP cursor modu boşta olduğunda
mode 2 sahipliği alır; kapanışta sahiplik hâlâ kendisindeyse mode 0'a immediate
olarak döner. Profil, imza, `CGame` veya mevcut cursor modu doğrulanamazsa sabit
offset çağrısı yapılmaz ve Win32/D3D fallback kullanılır.

0.4.9 düzeltmesi: RmlUi'nin `cursor: pointer` hover stili Win32
`SetCursor(IDC_HAND)` çağrısıyla SA-MP'nin Direct3D cursor'unu görsel olarak
ezebiliyordu. SA-MP cursor bridge modal sahipliğini aldığı sürece RmlUi sistem
arayüzünün native cursor güncellemeleri durdurulur; hover ve disabled durumları
artık aynı SA-MP cursor'unu korur. Modal kapanışından sonra gerçekleşen hover
reset'i de native cursor'a ulaşamaz. RmlUi cursor güncellemelerine yalnız fallback
modal gerçekten açıkken izin verilir.

0.4.10 görünüm iyileştirmesi: Etkin target seçenekleri hover sırasında daha açık
turkuaz arka plan, belirgin çerçeve ve parlak index rozeti kullanır. Normal durumda
aynı kalınlıkta saydam çerçeve bulunduğu için hover geçişi yerleşimi oynatmaz;
disabled seçenekler bu efekti almaz.

0.4.11 ilerlemesi: Runtime GTA sürecinin DPI farkındalık modunu değiştirmeden
pencere DPI değerini ve backbuffer/client oranını okur. RmlUi DP oranı bu iki
ölçeğin güvenli büyüğünden üretilir ve aşırı değerler sınırlandırılır. Document
içindeki tek `safe-zone` kökü kısa kenar overscan payını ve 16:9'dan geniş
backbuffer'larda merkezlenmiş yatay koruma alanını kullanır. Hesaplama saf core
fonksiyonu olarak 1080p, yüksek DPI, DPI virtualization, ultrawide ve uç oran
testleriyle doğrulanır. Top-right diagnostic badge GTA silah/para HUD alanını
ayrıca rezerve eder. Canlı 1920x1080 / 120 DPI oturumu `dpRatio=1.25` ve
`safe=27,27,27,27` üretti; rozet GTA HUD alanından ayrıldı, target modalı SA-MP
cursor mode 2 sahipliğini korudu ve kapanışta mode 0'a temiz biçimde döndü.

0.4.12 ilerlemesi: İstemciye platformdan bağımsız Türkçe ve İngilizce UI
katalogları eklendi. `OPENMP_PLUS_LOCALE` süreç tercihi önce, Windows kullanıcı
dili ikinci sırada değerlendirilir; tanınmayan veya eksik locale İngilizceye
güvenli biçimde düşer. Locale etiketi ve istemciye ait runtime, modifier ve modal
kapanış metinleri RmlUi data model'ine bağlanır. Server-owned target başlığı ve
option metinleri istemci tarafından çevrilmez. Locale ayrıştırma, override
önceliği, sistem dili ve fallback davranışı otomatik testlerle doğrulandı. Canlı
`tr-TR` oturumu `resolved=tr` kaydı üretti; Türkçe diagnostic metni doğru
çizilirken modal cursor açılış/kapanış yaşam döngüsü korunmaya devam etti.

0.4.13 ilerlemesi: RmlUi'nin yerleşik debugger kütüphanesi istemciye bağlandı,
ancak normal oyuncu oturumlarında kapalı tutuldu. Yalnız
`OPENMP_PLUS_UI_DEBUGGER=1` süreç tercihiyle hazırlanır ve `F10` basma kenarıyla
açılıp kapanır. Tuş basılı tutulduğunda tekrarlı toggle üretilmez. Debugger
görünürken target modalıyla aynı SA-MP cursor, cursor-warp koruması ve GTA pad
nötrleme katmanını kullanır; transport, dünya veya HUD görünürlük kapısı
kapanırsa zorla gizlenip input sahipliğini bırakır. Opt-in ayrıştırması ve
görünürlük durum makinesi otomatik testlerle doğrulandı. Canlı GTA SA 1.0 US
oturumunda debugger birden fazla kez açılıp kapatıldı, tıklamalar RmlUi tarafından
işlendi ve SA-MP cursor mode 2 her normal kapanışta mode 0'a döndü.

## 0.5 — Server-authoritative UI

- [x] Document session registry
- [x] Allowed action/slot sözleşmesi
- [x] Request expiration
- [x] Inventory/storage örneği
- [x] Payload fuzz testleri

Çıkış kapısı: İstemci, açılmamış document veya izin verilmemiş action için Pawn
callback'i tetikleyememelidir.

0.5.0 ilerlemesi: Her Pawn yayını rastgele document session kimliği, kesin TTL,
en fazla 16 tipli slot ve 8 izinli action taşır. Action belirli bir slotla birebir
eşleşir; disabled action/slot, yanlış session/document/slot, süre sonu ve izinsiz
payload component registry'sinde callback öncesi reddedilir. `CloseOnSuccess`
başarılı isteği callback'ten önce tüketir.

RmlUi server'dan keyfi document veya asset yolu yüklemez; paketli foundation
şablonu server-owned data model'i gösterir. Render event'i 16 öğelik kuyruğa
yazılır ve transport worker güncel snapshot üzerinde yeniden doğrular.
`/ompstorage` örneği etkin, kilitli ve document-geneli action sözleşmelerini
gösterir. Protocol truncation corpus'u, trailing/forged length, oversized payload,
registry güvenlik matrisi, stale istemci event'i ve input lease kapanışları otomatik
test kapsamındadır.

Canlı doğrulama: GTA SA 1.0 US oturumunda `/ompstorage` iki slot ve üç action ile
açıldı. `action=1, slot=1` render kuyruğu ve transport doğrulamasından geçip sunucu
registry'sinde tüketildi; sunucunun close cevabı document'i kapattı ve SA-MP cursor
mode 2'den mode 0'a döndü. Timeout ve ESC kapanışları da input lease bırakma yolunu
tamamladı. Kapanış frame'inde RmlUi `data-for` dizilerinin aynı anda boşaltılması
bir frame ertelendi; son Win32 ASI, component, AMX ve UI asset hash'leri canlı
dizinlerle birebir eşleştirildi.

## 0.6 — Release platform

- [x] Signed manifest
- [x] Stable ve canary kanalları
- [x] Atomic update ve rollback
- [x] Component/client uyumluluk tablosu
- [x] Source, storage ve live hash doğrulaması

Çıkış kapısı: Eksik veya geçersiz imzalı paket kurulmadan reddedilmelidir.

0.6.0 ilerlemesi: Release manifest'i paket dosyalarının scope, güvenli göreli yol,
boyut ve SHA-256 değerlerini taşır; exact manifest byte'ları en az RSA-3072
trusted key ile imzalanır. Public key paketten güven kaynağı olarak okunmaz,
kurucuya ayrı `TrustedPublicKeyPath` ile verilir ve fingerprint manifest ile
eşleştirilir. Stable/canary kanal dizinleri değiştirilemez sürüm kökleri kullanır
ve beklenen kanal kurulmadan önce doğrulanır.

Kurucu client ve server köklerinde aynı volume üzerinde stage/backup hazırlar,
orijinal dosyaları işlem günlüğüyle korur ve herhangi bir apply veya son-hash
hatasında ters sırayla otomatik geri alır. Commit edilmiş işlem ayrıca bağımsız
restore komutuyla geri sarılabilir. Compatibility tablosu protocol, client,
component, GTA, SA-MP ve open.mp sınırlarını kanal bazında tanımlar. Otomatik
release testi; manifest/payload tahrifi, yanlış kanal, path traversal, immutable
release, source-storage-live hash eşitliği, başarılı kurulum, manuel rollback ve
yarıda hata sonrası otomatik rollback senaryolarını kapsar.

Canlı doğrulama: Gerçek Win32 ASI, component, Pawn AMX ve UI assetlerinden dokuz
artifact'lı `canary/0.6.0` paketi yerel RSA-3072 doğrulama anahtarıyla imzalandı.
Transactional installer önceki 0.5 dosyalarını backup'a taşıyıp paketi iki canlı
köke uyguladı. İmza, storage, source ve live kapılarının tamamı `valid` döndü;
yeniden başlatılan sunucu `OpenMP+ (0.6.0.0)` component'ini yükledi ve port 7777
üzerinde foundation-ready durumuna ulaştı. Bu paket veya anahtar GitHub'a
yayınlanmadı.

## 1.0 — Stable platform

- [ ] Kararlı Pawn API
- [ ] Geriye uyumluluk politikası
- [ ] Target, UI ve Vehicle modülleri
- [ ] Crash diagnostics
- [ ] Sürüm yükseltme rehberi
- [ ] Tam entegrasyon test paketi

# UI runtime

## D3D9 backend

İstemci runtime'ı `d3d9_render` modülünü transport modülünden önce başlatır.
Backend ikinci bir Direct3D cihazı üretmez; GTA SA 1.0 US executable içindeki
mevcut `IDirect3DDevice9` işaretçisinin hazır olmasını bekler.

Cihaz bulunduğunda bütün süreçte paylaşılan D3D9 vtable belleği değiştirilmez.
Yalnızca oyun cihazı için 119 girişlik bir kopya oluşturulur ve şu girişler
backend callback'lerine yönlendirilir:

- `Reset`: vtable 16
- `Present`: vtable 17
- `EndScene`: vtable 42

Bu yaklaşım hook kapsamını tek cihaz nesnesiyle sınırlar. Modül kapanırken cihaz
hâlâ backend vtable'ını kullanıyorsa özgün vtable atomik olarak geri yüklenir.
Başka bir modül cihaz hook'unu sonradan değiştirmişse onun işaretçisi ezilmez.

## Frame sözleşmesi

Normal yol, bir frame'deki ilk `EndScene` çağrısından hemen önce render
callback'ini çalıştırır. Oyun `EndScene` üretmediyse `Present` içinde güvenli
`BeginScene`/`EndScene` fallback'i kullanılır. Aynı present aralığında callback
yalnızca bir kez çalışır.

Gameplay sırasında kullanılan 2048 genişlikli ara surface'ler gerçek backbuffer
değildir ve UI çizimi için reddedilir. Backend aktif render target'ın COM
kimliğini implicit swap-chain backbuffer'ı ile karşılaştırır. `Present`
fallback'i de yalnız backbuffer zaten aktifse çizim yapar; oyunun
render-target veya depth-stencil bağlarını değiştirmez. Böylece overlay ara
surface ile yeniden kompozitlenip üst üste binmez.

Callback şu salt-okunur context'i alır:

- mevcut D3D9 cihazı
- GTA pencere handle'ı
- viewport genişliği ve yüksekliği
- monoton frame numarası

Render öncesinde `D3DSBT_ALL` state block alınır ve callback tamamlandığında geri
uygulanır. UI kodu exception üretirse exception oyun render döngüsüne taşınmaz;
state yine geri yüklenir ve hata yalnızca bir kez loglanır.

## Device reset

`Reset` öncesinde `deviceLost`, başarılı reset sonrasında `deviceReset` callback'i
çalışır. RmlUi renderer texture'ları D3D9 managed pool'da tutar; bu nedenle reset
boyunca korunurlar. Callback'ler yaşam döngüsü ve teşhis için aynı olayları RmlUi
modülüne iletir.

## RmlUi context

İstemci RmlUi Core'u `d3d5793ca4caba7e14e368186acc2c6a5233af98`,
FreeType'ı `534ad3456055ee1f65ecde3bcf22a656a31514d1` commit'lerinde statik
bağlar. İlk geçerli oyun frame'inde:

1. System, file ve D3D9 render interface'leri kaydedilir.
2. Paketli Lato fontu FreeType ile yüklenir.
3. Viewport boyutunda `openmp-plus` context'i oluşturulur.
4. `foundation.rml` pasif document olarak yüklenir; görünürlük kapısı açılana
   kadar gizli tutulur.

Context her frame update/render edilir ve viewport değişince boyutu yenilenir.
Renderer, RmlUi'nin premultiplied-alpha sözleşmesini `ONE / INV_SRC_ALPHA`
blend ile uygular. Geometry, scissor, üretilen font texture'ları ve sıkıştırmasız
24/32-bit TGA assetleri desteklenir.

## DPI ve safe-zone

Runtime GTA sürecinin DPI farkındalık modunu değiştirmez. Pencerenin salt-okunur
DPI değeri `GetDpiForWindow` ile alınır; API bulunamazsa window device context
değeri kullanılır. RmlUi density-independent pixel oranı, `dpi / 96` ile
backbuffer/client ölçeğinin güvenli büyüğünden hesaplanır ve `1.0–2.5` aralığında
tutulur. Böylece hem DPI-aware hem de Windows tarafından sanallaştırılan legacy
pencere düzenlerinde `dp` değerleri fiziksel render alanıyla eşleşir.

`foundation.rml` bütün passive ve modal içeriği tek `safe-zone` kökü altında
tutar. Temel inset kısa kenarın yüzde 2,5'idir; DPI'ya bağlı alt/üst sınırlar
aşırı küçük veya büyük boşlukları önler. 16:9'dan geniş backbuffer'larda yatay
inset merkezlenmiş 16:9 tasarım alanını koruyacak şekilde büyür ve ekran
genişliğinin yüzde 22'sinde sınırlandırılır. Dikey inset yüzde 12'yi aşmaz.
Inset'ler fiziksel `px`, görsel ölçüler ise DPI ölçekli `dp` olarak uygulanır.
Top-right diagnostic badge ayrıca GTA silah/para HUD alanı için `300dp` yatay
rezerv kullanır; target prompt ve modal merkezlenmiş safe-zone alanında kalır.

Layout yalnız hesaplanan değer değiştiğinde RmlUi document'ini kirletir.
`calculateUiViewportLayout` platformdan bağımsızdır ve 1080p, 4K/200% DPI,
DPI virtualization, 21:9 ve aşırı ultrawide girdileriyle otomatik test edilir.

## Data model binding

`openmp_plus` adlı RmlUi data model'i document yüklenmeden önce oluşturulur.
Model runtime durumu ile server-owned target snapshot'ının active, prompt/menu,
context/target kimliği, başlık, birincil aksiyon ve seçenek dizisi alanlarını
bağlar. `TargetUiOption` struct ve seçenek array tipi RmlUi type register'a açıkça
kaydedilir.

Transport worker `TargetController` durumunu yalnız kendi thread'inde değiştirir
ve her anlamlı geçişten sonra kilitli, kopyalanabilir bir snapshot yayınlar.
Render thread bu kopyayı `TargetUiModel` değerine dönüştürür; yalnız değişen
alanları `DirtyVariable` ile işaretler. Böylece RmlUi hiçbir zaman worker-owned
controller belleğine doğrudan erişmez.

`foundation.rml` modelden passive ALT prompt'u ve menu açıkken tıklanabilir seçenek
listesi üretir.

## Localization

İstemciye ait sabit UI metinleri platformdan bağımsız Türkçe ve İngilizce
kataloglarda tutulur. Runtime başlatılırken önce `OPENMP_PLUS_LOCALE` süreç
değişkeni, ardından Windows `GetUserDefaultLocaleName` sonucu değerlendirilir.
`tr`, `tr-TR` ve alt çizgili locale biçimleri Türkçeyi; `en` ve bölgesel İngilizce
etiketleri İngilizceyi seçer. Tercih geçersizse sistem dili denenir; ikisi de
desteklenmiyorsa güvenli varsayılan İngilizcedir.

Seçilen `ui_locale`, runtime durum metni, target modifier tuşu ve modal kapanış
ipuçları `openmp_plus` data model'ine bağlanır. Document köküne aynı locale için
`lang` niteliği yazılır. Target başlığı, birincil aksiyon ve option etiketleri
server-owned protokol verisidir; istemci bunları tahmin ederek veya yerel sözlükle
çevirmez. Çok dilli gameplay metni gerektiğinde sunucu oyuncunun diline göre doğru
metni snapshot içinde gönderir.

## Geliştirme debugger'ı

RmlUi'nin yerleşik debugger hedefi istemciye statik bağlanır, fakat üretim
oyuncuları için varsayılan olarak başlatılmaz. Debugger yalnız launcher veya GTA
sürecinde `OPENMP_PLUS_UI_DEBUGGER=1` bulunduğunda RmlUi context'i üzerine
hazırlanır. Oyun dünyası ve passive UI görünürken `F10` tuşunun basma kenarı
debugger görünürlüğünü değiştirir; tuşun basılı tutulması tekrar toggle üretmez.

Debugger görünürken RmlUi mouse olayları, SA-MP cursor bridge, GTA
`SetCursorPos` koruması ve `CPad` nötrleme katmanı target modalıyla ortak
kullanılır. Böylece element inspector veya data-model panellerine tıklamak
kamerayı, karakteri ya da silah kontrolünü çalıştırmaz. `F10` ile kapanışta cursor
ve input sahipliği bırakılır. Transport bağlantısı, dünya/HUD hazır durumu veya
ana UI görünürlük kapısı kapanırsa debugger otomatik gizlenir; yeniden görünür
olduğunda kullanıcı tekrar `F10` basmalıdır.

Geçici PowerShell test oturumu:

```powershell
$env:OPENMP_PLUS_UI_DEBUGGER = "1"
Start-Process "C:\path\to\omp-launcher.exe"
```

Ortam değişkeni launcher sürecinden GTA alt sürecine miras kalır. Değişken
ayarlanmadan başlayan oturumda debugger dokümanları oluşturulmaz ve `F10` normal
oyun davranışına bırakılır.

## Event bridge ve modal input

Data model'deki `target_select` callback'i render thread'inde yalnız seçili option
kimliği ile modeldeki context/target kimliklerini kopyalar. Komut, transport
modülündeki en fazla 16 öğelik kilitli kuyruğa yazılır; render callback'i
`TargetController` veya RakClient nesnesine doğrudan dokunmaz.

Transport worker kuyruktaki her komutu kendi güncel target snapshot'ı ile
karşılaştırır. Context aktif ve modal açık değilse, kimlikler değişmişse ya da
option yok/devre dışıysa komut stale kabul edilip bırakılır. Geçerli komut
`TargetController::select` üzerinden `TARGET_SELECT` paketine dönüşür; component
aynı seçimi server-owned registry ve sona erme süresiyle tekrar doğrular.

Modal açık ve görünürken Win32 cursor konumu her frame RmlUi context'ine aktarılır;
sol tuş kenarları `ProcessMouseButtonDown/Up` olaylarına çevrilir. Runtime cursor
gösterim sayacını ve önceki clip rectangle'ını saklar. Menü kapanınca, UI
gizlenince veya runtime durunca tuş durumu bırakılır, cursor sayacı dengelenir ve
önceki clip alanı geri yüklenir.

0.4.6 ile modal input lease'i fiziksel GTA input katmanına da uygulanır. Yalnız
diskteki GTA SA 1.0 US imzası eşleştiğinde `CPad::UpdatePads` girişine sahiplik
kontrollü bir trampoline kurulur. Giriş başka bir ASI tarafından `E9` detour ile
yakalanmışsa mevcut hedef özgün zincir olarak korunur ve OpenMP+ temizliği onun
ardından çalışır. Özgün update tamamlandıktan sonra iki pad'in current/old
controller state'leri, geçici keyboard/joystick/mouse state'leri ve global
keyboard/mouse buffer'ları temizlenir. Modal kapanışında ESC, ALT ve fare tuşları
fiziksel olarak bırakılana kadar temizlik sürer; ardından dört frame geçiş
temizliği uygulanır. Böylece düşük FPS veya uzun basış aynı ESC kenarını GTA
pause menüsüne, aynı fare kenarını da ateş/nişan kontrolüne sızdıramaz.

GTA executable'ın `USER32!SetCursorPos` IAT slot'u da sahiplik kontrolüyle
değiştirilir. Modal açıkken cursor merkezleme çağrısı başarılı kabul edilip
uygulanmaz; modal kapalıyken özgün fonksiyona zincirlenir. Kapanışta yalnız slot
hâlâ runtime hook'unu gösteriyorsa geri yüklenir. Bu iki katman tıklamanın kamerayı
döndürmesini, WASD'nin karakteri hareket ettirmesini ve ESC'nin aynı anda GTA
pause menüsünü açmasını engeller.

SA-MP 0.3.DL-R1 giriş noktası (`0x0FDB60`), `CGame` referansı ve
`SetCursorMode` prologue imzası doğrulanırsa modal cursor sahipliği SA-MP'ye
verilir. Yalnız mevcut cursor mode 0 iken mode 2 alınır. Kapanışta mod hâlâ 2 ve
aynı `samp.dll` / `CGame` örneği etkinse mode 0'a immediate dönüş yapılır. Böylece
Direct3D cursor görünürlüğü, kamera kilidi ve input yeniden etkinleştirme gecikmesi
SA-MP chat/dialog koduyla aynı yaşam döngüsünü kullanır.

RmlUi `SetMouseCursor` istekleri yalnız fallback modal açıkken native cursor'a
uygulanır. Bu kapı `cursor: pointer`, unavailable ve diğer hover stillerinin
SA-MP Direct3D cursor'unu ezmesini engeller. Modal kapanışını izleyen context
update'ındaki hover reset'i de Win32 cursor'u yeniden görünür yapamaz.

Etkin target option hover durumu arka planı, sabit genişlikteki çerçeveyi ve index
rozetini birlikte vurgular. Disabled option `pointer-events: none` kullandığı için
aynı hover durumuna girmez.

Profil veya runtime pointer doğrulanamazsa sabit offset çağrısı yapılmaz.
Fallback, Direct3D cursor sahipliğini önceki görünürlük değerine göre izler;
Win32 display counter, clip rectangle ve oyun merkezi geri yükleme korumalarını
uygular. Her iki kapanış da seçim, ESC, sağ tık, timeout, disconnect ve runtime
stop yollarının tamamında ortaktır.

## Görünürlük kapısı

Passive UI yalnız istemci transport handshake'i `ready` durumundayken, GTA oyuncu
dünyası ve HUD hazırken gösterilir. GTA SA 1.0 US ana menü, pause ve front-end
menü bayraklarından herhangi biri aktifse document aynı frame içinde gizlenir.
Bu nedenle yükleme ekranı ve ESC menüsü OpenMP+ overlay'i içermez. Oyuna dönüldüğünde
aynı document yeniden gösterilir. Sabit GTA durum adreslerinden biri güvenle
okunamazsa politika fail-closed davranır ve UI çizmez.

## Asset katmanı

Çalışma kökü ASI dosyasının yanındaki `openmp-plus/ui` dizinidir. Paketleme
adımı buraya `foundation.rml`, `theme.rcss`, Lato TTF ve fontun OFL lisansını
kopyalar. RmlUi ve FreeType lisansları da yanındaki `openmp-plus/licenses`
dizinine yerleştirilir. File interface boş, mutlak, kök belirten, 1024 karakteri
aşan, gömülü-null içeren veya `..` ile üst dizine çıkmaya çalışan yolları
reddeder. Canonical yol kontrolü, kök içindeki bir junction/symlink üzerinden
dışarı çıkılmasını da engeller.

Bu katman ağdan gelen keyfi dosya yollarına güvenmez; sonraki document yükleme
API'leri de aynı kök-sınırlı çözümleyiciyi kullanacaktır.

Windows legacy file virtualization etkinse `GetModuleFileName` istenen fiziksel
yolu döndürebilirken modül gerçekte kullanıcının `VirtualStore` kopyasından
yüklenebilir. Runtime modül dosyasını read-only handle ile açıp
`GetFinalPathNameByHandle` üzerinden gerçek backing path'i çözer. Böylece ASI ile
RML/font dosyaları aynı canonical kökte kalır; fiziksel kurulumda yol değişmez.

## Kapsam

Bu milestone D3D9 yaşam döngüsü, gerçek RmlUi context'i, paketli asset yüzeyi,
server-owned target data model binding'i ve modal target event bridge'ini kapsar.

## Doğrulama

28 Temmuz 2026 tarihli `0.4.4` Release/Win32 build'i GTA SA 1.0 US üzerinde
mevcut oyun cihazına bağlandı; `foundation.rml` yüklendi ve ilk D3D9 geometry
batch'i çizildi. Canlı log gameplay'in `2048x1024` ara target'ının reddedildiğini
ve `1920x1080` backbuffer'ın kullanıldığını doğruladı. Gameplay ve ESC ekran
yakalamalarında ara target kaynaklı ikinci overlay oluşmadı; görünürlük kapısı
yükleme ve ESC menüsünde document'i tamamen gizledi.

`openmp_plus` model'i RML yüklenmeden önce başarıyla bağlandı. Server'dan gelen
target `1001`, başlık ve tek option ile `active=1` olarak prompt'a yansıdı; beş
saniyelik süre sonunda `active=0`, `target=0`, `options=0` güncellemesi prompt'u
temizledi. Model/RML logunda error veya warning oluşmadı. Oyun normal kapandı ve
yeni CrashInfo kaydı oluşmadı.

0.4.5 Event Bridge doğrulamasında `/omptarget` context'i ALT ile modal açıldı;
runtime cursor'u etkinleştirdi ve backbuffer'a ölçeklenmiş `x=821, y=370`
konumundaki sol tık RmlUi `target_select` callback'ine ulaştı. Callback seçimi
kuyruğa yazdı, transport worker aynı context için `option=1` event'ini kabul etti
ve server `TARGET_CLEAR` döndürdü. Model `active=0` durumuna geçerken modal mouse
yaşam döngüsü bırakıldı. Strict Release/Win32 build ile core ve client-load smoke
testlerinin ikisi de geçti.

0.4.6 Release/Win32 paketi etkin VirtualStore kurulumuna taşındı ve ASI hash'i
build çıktısıyla eşleşti. GTA SA 1.0 US açılış logu `CPad neutralize` ile
`cursor-warp guard` katmanlarının birlikte kurulduğunu doğruladı. Aynı paketin
server component'i `0.4.6.0` olarak yüklendi; 30 saniyelik Pawn örneği derlenip
canlı filterscript ile hash eşitliği doğrulandı. Core ve client-load smoke
testlerinin ikisi de geçti. Gerçek SA-MP oturumunda modal input blokajı açılışla
aynı frame zincirinde etkinleşti; cursor farklı ekran noktalarında hareket ederken
modal açık kaldı ve seçenek tıklaması worker ile server doğrulamasından geçip
`TARGET_CLEAR` ile tamamlandı.

0.4.7 Release/Win32 paketiyle aynı akış yeniden çalıştırıldı. Seçenek tıklaması
server tarafından kabul edilip target temizlendikten sonra, chat veya başka bir
front-end geçişi yapılmadan kapanış kaydı
`foreground=1 displayCount=-1 recentered=1` verdi. Bu değerler GTA penceresi
foreground iken OS cursor sayacının görünmez aralığa indirildiğini ve cursor'un
oyun merkezine geri alındığını doğruladı. Core ve client-load smoke testlerinin
ikisi de geçti.

0.4.9 Release/Win32 paketi VirtualStore kurulumuna taşındı ve kaynak/canlı ASI
SHA-256 değeri eşleşti. Gerçek DL-R1 oturumunda target modalı SA-MP cursor mode
2 ile açıldı; option hover ve tıklama boyunca aynı cursor sahipliği korundu.
Server seçimi kabul etti, kapanış kaydı
`currentMode=2 finalMode=0 released=1` verdi ve izleyen gameplay karesinde native
cursor görünmedi. Core ve client-load smoke testlerinin ikisi de geçti.

0.4.10 Release/Win32 paketi ve güncel `theme.rcss` canlı VirtualStore kurulumuna
taşındı. Gerçek DL-R1 oturumunda cursor option üzerine getirildiğinde SA-MP cursor
şekli korunurken option arka planı, çerçevesi ve index rozeti hover renklerine
geçti; sabit 1dp çerçeve sayesinde menü yerleşimi değişmedi. Core ve client-load
smoke testlerinin ikisi de geçti.

0.4.11 Release/Win32 paketi ve güncel UI assetleri canlı VirtualStore kurulumuna
taşındı. 1920x1080 backbuffer ve 120 DPI ile runtime `dpRatio=1.25` ve
`safe=27,27,27,27` hesapladı. Görsel kontrolde diagnostic badge, ayrılmış `300dp`
alan sayesinde GTA silah/para HUD'una binmedi; target prompt safe-zone içinde
kaldı. Aynı oturumda modal SA-MP cursor mode 2 ile açıldı ve kapanışta
`currentMode=2 finalMode=0 released=1` kaydı üretildi. Core ve client-load smoke
testlerinin ikisi de geçti.

0.4.12 Release/Win32 paketi ve yerelleştirilmiş `foundation.rml` canlı
VirtualStore kurulumuna taşındı; kaynak/canlı ASI ile UI asset hash'leri eşleşti.
Windows kullanıcı dili `tr-TR` olan gerçek GTA SA oturumu
`override=<auto> system=tr-TR resolved=tr` kaydı üretti ve diagnostic badge
`Veri modeli hazır` metnini Türkçe karakterlerle çizdi. Target modalı aynı
oturumda SA-MP cursor mode 2 ile açılıp kapandı; kapanış kaydı
`finalMode=0 released=1` verdi. Strict portable test paketi ile Release/Win32 core
ve client-load smoke testleri geçti.

0.4.13 Release/Win32 ASI ve component paketi canlı kuruluma taşındı; kaynak ve
canlı SHA-256 değerleri eşleşti. Sunucu component'i `OpenMP+ 0.4.13.0` olarak
yüklendi ve Legacy Network port 7777 üzerinde başladı. Debugger opt-in ile açılan
gerçek GTA SA 1.0 US oturumunda `RmlUi developer debugger initialized` kaydı
üretildi. `F10` ile tekrarlı açma/kapatma, RmlUi debugger kontrollerine mouse
tıklamaları ve target modalıyla eşzamanlı görünürlük denendi. Normal kapanışlar
`currentMode=2 finalMode=0 released=1` üretti; transport görünürlüğü kapanınca
debugger zorla gizlenip modal input bırakıldı. Portable test paketi ile
Release/Win32 core ve client-load smoke testleri geçti.

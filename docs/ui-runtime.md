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
çalışır. RmlUi renderer, font atlası, texture ve benzeri default-pool kaynaklarını
bu iki olay üzerinden bırakıp yeniden oluşturacaktır.

## Kapsam

Bu milestone yalnız D3D9 yaşam döngüsü ve güvenli render callback yüzeyidir.
Document, asset, data model, input event bridge ve gerçek target görünümü sonraki
0.4 maddeleridir.

## Doğrulama

28 Temmuz 2026 tarihli Release/Win32 build'i GTA SA 1.0 US üzerinde mevcut oyun
cihazına `1920x1080` viewport ile bağlandı ve ilk frame callback'ini üretti. Aynı
oturumda SA-MP 0.3.DL-R1 transport handshake'i `ready` durumuna geçti, target
context alındı, oyun yanıt vermeye devam etti ve yeni CrashInfo kaydı oluşmadı.

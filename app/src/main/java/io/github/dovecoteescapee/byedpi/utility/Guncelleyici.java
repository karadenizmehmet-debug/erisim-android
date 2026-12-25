/*
 * Uygulama içi güncelleme.
 * Release'teki sürüm dosyasına bakar, yeni APK'yı indirir, özetini doğrular ve kurar.
 * Android 12 ve üstünde kendi güncellemesini çoğu zaman sormadan kurar; eskilerde sistem onayı çıkar.
 * Mehmet Karadeniz, 2026-2027
 */
package io.github.dovecoteescapee.byedpi.utility;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class Guncelleyici {

    public enum Asama { YOK, INIYOR, HAZIR, IZIN_GEREKLI, KURULUYOR, GUNCEL, HATA }

    public interface Dinleyici {
        /** Ana iş parçacığında çağrılır. mesaj, kullanıcıya gösterilecek hazır yazıdır. */
        void degisti(Asama asama, String mesaj, int yuzde);
    }

    private static final String KOK = "https://github.com/karadenizmehmet-debug/erisim-android/releases/download/latest/";
    private static final String SURUM_DOSYASI = "surum.json";
    /** Yalnız özel depolarda dolu: en son Release'i okuyabilen belirteç. */
    private static final String BELIRTEC = "";
    private static final String DEPO = "";
    private static final long ARALIK = 30 * 60 * 1000L;

    private final Activity ekran;
    private final Dinleyici dinleyici;
    private final Handler ana = new Handler(Looper.getMainLooper());
    private final ExecutorService isci = Executors.newSingleThreadExecutor();
    private final String eylem;

    private Asama asama = Asama.YOK;
    private String yeniAd = "";
    private File apk;
    private long sonBakis;
    private boolean kapali;
    private boolean iznePenceresi;

    private final BroadcastReceiver sonuc = new BroadcastReceiver() {
        @Override
        public void onReceive(Context c, Intent i) {
            int d = i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
            Log.i("Guncelleyici", "kurulum sonucu " + d + " " + i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
            if (d == PackageInstaller.STATUS_PENDING_USER_ACTION) {
                Intent onay = onayEkrani(i);
                try {
                    if (onay == null) throw new IllegalStateException("onay ekranı yok");
                    ekran.startActivity(onay);
                    bildir(Asama.HAZIR, "Kurulumu açılan pencerede onayla", 100);
                } catch (Exception e) {
                    bildir(Asama.HATA, "Kurulum ekranı açılamadı", 0);
                }
            } else if (d == PackageInstaller.STATUS_FAILURE_ABORTED) {
                bildir(Asama.HAZIR, "Sürüm " + yeniAd + " hazır", 100);
            } else if (d == PackageInstaller.STATUS_FAILURE_CONFLICT
                    || d == PackageInstaller.STATUS_FAILURE_INCOMPATIBLE) {
                bildir(Asama.HATA, "Kurulamadı: imza farklı. Uygulamayı bir kez kaldırıp yeniden kur", 0);
            } else if (d == PackageInstaller.STATUS_FAILURE_STORAGE) {
                bildir(Asama.HATA, "Kurulamadı: cihazda yer kalmamış", 0);
            } else if (d != PackageInstaller.STATUS_SUCCESS) {
                bildir(Asama.HATA, "Kurulamadı. Dokunup yeniden dene", 0);
            }
        }
    };

    public Guncelleyici(Activity ekran, Dinleyici dinleyici) {
        this.ekran = ekran;
        this.dinleyici = dinleyici;
        this.eylem = ekran.getPackageName() + ".KURULUM_SONUCU";
        IntentFilter f = new IntentFilter(eylem);
        if (Build.VERSION.SDK_INT >= 33) ekran.registerReceiver(sonuc, f, Context.RECEIVER_NOT_EXPORTED);
        else ekran.registerReceiver(sonuc, f);
    }

    /** Activity.onDestroy içinde çağır. */
    public void kapat() {
        if (kapali) return;
        kapali = true;
        ekran.unregisterReceiver(sonuc);
        isci.shutdownNow();
    }

    /** onResume içinde çağır: yarım saatte bir bakar. İzin ekranından dönüldüyse kuruluma devam eder. */
    public void bak() {
        if (iznePenceresi) {
            iznePenceresi = false;
            if (izinVar()) { kur(); return; }
        }
        // Onay penceresi kapatılıp dönüldüyse yönergeyi yeniden yaz
        if (asama == Asama.HAZIR) bildir(Asama.HAZIR, "Sürüm " + yeniAd + " hazır", 100);
        if (asama == Asama.YOK || asama == Asama.GUNCEL || asama == Asama.HATA) denetle(false);
    }

    /** Sürüm yazısına veya güncelleme düğmesine basılınca çağır. */
    public void dokun() {
        if (asama == Asama.HAZIR || asama == Asama.IZIN_GEREKLI) kur();
        else if (asama != Asama.INIYOR && asama != Asama.KURULUYOR) denetle(true);
    }

    public Asama asama() { return asama; }

    // ---------- denetle ve indir ----------

    private void denetle(final boolean elle) {
        long simdi = System.currentTimeMillis();
        if (kapali || (!elle && simdi - sonBakis < ARALIK)) return;
        if (DEPO.length() > 0 && BELIRTEC.length() == 0) {
            if (elle) bildir(Asama.HATA, "Güncelleme anahtarı bu sürüme eklenmemiş", 0);
            return;
        }
        sonBakis = simdi;
        isci.execute(new Runnable() {
            @Override
            public void run() {
                boolean yeniVar = false;
                try {
                    JSONObject s = new JSONObject(new String(oku(adres(SURUM_DOSYASI)), "UTF-8"));
                    if (s.getLong("kod") <= kuruluKod()) {
                        gonder(elle ? Asama.GUNCEL : Asama.YOK, "Uygulama güncel", 0);
                        return;
                    }
                    yeniVar = true;
                    yeniAd = s.getString("ad");
                    apk = indir(s.getString("apk"), s.getString("sha256"), s.getLong("boyut"));
                    gonder(Asama.HAZIR, "Sürüm " + yeniAd + " hazır", 100);
                } catch (Exception e) {
                    sonBakis = 0;
                    // Bağlantı yoksa kendiliğinden bakışta kullanıcıyı rahatsız etme
                    if (elle || yeniVar) gonder(Asama.HATA, "Güncelleme alınamadı. İnternet bağlantısını denetle", 0);
                }
            }
        });
    }

    private File indir(String ad, String ozet, long boyut) throws Exception {
        File klasor = new File(ekran.getCacheDir(), "guncelleme");
        klasor.mkdirs();
        File hedef = new File(klasor, ozet + ".apk");
        if (hedef.isFile() && ozet.equalsIgnoreCase(ozetAl(hedef))) return hedef;
        File[] eski = klasor.listFiles();
        if (eski != null) for (File f : eski) f.delete();

        HttpURLConnection b = ac(adres(ad));
        try (InputStream g = b.getInputStream(); OutputStream c = new FileOutputStream(hedef)) {
            byte[] t = new byte[64 * 1024];
            long alinan = 0;
            int n, son = -1;
            while ((n = g.read(t)) > 0) {
                if (kapali) throw new IOException("kapandı");
                c.write(t, 0, n);
                alinan += n;
                int y = boyut > 0 ? (int) Math.min(100, alinan * 100 / boyut) : 0;
                if (y != son) { son = y; gonder(Asama.INIYOR, "Sürüm " + yeniAd + " iniyor, %" + y, y); }
            }
        } finally {
            b.disconnect();
        }
        if (!ozet.equalsIgnoreCase(ozetAl(hedef))) {
            hedef.delete();
            throw new IOException("özet tutmuyor");
        }
        return hedef;
    }

    /** Herkese açık depoda sabit adres; özel depoda en son Release'teki dosyanın API adresi. */
    private String adres(String ad) throws Exception {
        if (DEPO.length() == 0) return KOK + ad;
        JSONObject r = new JSONObject(new String(
                oku("https://api.github.com/repos/" + DEPO + "/releases/latest"), "UTF-8"));
        JSONArray v = r.getJSONArray("assets");
        for (int i = 0; i < v.length(); i++) {
            if (ad.equals(v.getJSONObject(i).getString("name"))) return v.getJSONObject(i).getString("url");
        }
        throw new IOException("dosya yok: " + ad);
    }

    private byte[] oku(String adres) throws Exception {
        HttpURLConnection b = ac(adres);
        try (InputStream g = b.getInputStream()) {
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] t = new byte[8192];
            int n;
            while ((n = g.read(t)) > 0) o.write(t, 0, n);
            return o.toByteArray();
        } finally {
            b.disconnect();
        }
    }

    /** Yönlendirmeleri elle izler: belirteç yalnız api.github.com'a gider. */
    private HttpURLConnection ac(String adres) throws Exception {
        URL u = new URL(adres);
        for (int i = 0; i < 6; i++) {
            if (!"https".equals(u.getProtocol())) throw new IOException("güvensiz adres");
            HttpURLConnection b = (HttpURLConnection) u.openConnection();
            b.setInstanceFollowRedirects(false);
            b.setUseCaches(false);
            b.setConnectTimeout(15000);
            b.setReadTimeout(30000);
            if (BELIRTEC.length() > 0 && "api.github.com".equals(u.getHost())) {
                b.setRequestProperty("Authorization", "Bearer " + BELIRTEC);
                b.setRequestProperty("Accept", u.getPath().contains("/assets/")
                        ? "application/octet-stream" : "application/vnd.github+json");
            }
            int k = b.getResponseCode();
            if (k == 200) return b;
            String yeni = b.getHeaderField("Location");
            b.disconnect();
            if (k < 300 || k > 399 || yeni == null) throw new IOException("HTTP " + k);
            u = new URL(u, yeni);
        }
        throw new IOException("çok fazla yönlendirme");
    }

    private static String ozetAl(File f) throws Exception {
        MessageDigest m = MessageDigest.getInstance("SHA-256");
        try (InputStream g = new FileInputStream(f)) {
            byte[] t = new byte[64 * 1024];
            int n;
            while ((n = g.read(t)) > 0) m.update(t, 0, n);
        }
        StringBuilder s = new StringBuilder();
        for (byte x : m.digest()) s.append(String.format("%02x", x & 0xff));
        return s.toString();
    }

    @SuppressWarnings("deprecation")
    private long kuruluKod() throws Exception {
        PackageInfo p = ekran.getPackageManager().getPackageInfo(ekran.getPackageName(), 0);
        return Build.VERSION.SDK_INT >= 28 ? p.getLongVersionCode() : p.versionCode;
    }

    // ---------- kur ----------

    private boolean izinVar() {
        return Build.VERSION.SDK_INT < 26 || ekran.getPackageManager().canRequestPackageInstalls();
    }

    private void kur() {
        final File f = apk;
        if (f == null || !f.isFile()) { denetle(true); return; }
        if (!izinVar()) {
            iznePenceresi = true;
            bildir(Asama.IZIN_GEREKLI, "Açılan ekranda izin ver, sonra geri dön", 100);
            try {
                ekran.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:" + ekran.getPackageName())));
            } catch (Exception e) {
                iznePenceresi = false;
                bildir(Asama.IZIN_GEREKLI, "Ayarlar'dan bu uygulamaya uygulama yükleme izni ver", 100);
            }
            return;
        }
        bildir(Asama.KURULUYOR, "Sürüm " + yeniAd + " kuruluyor", 100);
        isci.execute(new Runnable() {
            @Override
            public void run() {
                try {
                    oturumlaKur(f);
                } catch (Exception e) {
                    gonder(Asama.HATA, "Kurulum başlatılamadı. Dokunup yeniden dene", 0);
                }
            }
        });
    }

    private void oturumlaKur(File f) throws Exception {
        PackageInstaller k = ekran.getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams p =
                new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        p.setAppPackageName(ekran.getPackageName());
        p.setSize(f.length());
        if (Build.VERSION.SDK_INT >= 31) {
            p.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
        }
        int no = k.createSession(p);
        PackageInstaller.Session o = k.openSession(no);
        try {
            try (InputStream g = new FileInputStream(f); OutputStream c = o.openWrite("yeni.apk", 0, f.length())) {
                byte[] t = new byte[64 * 1024];
                int n;
                while ((n = g.read(t)) > 0) c.write(t, 0, n);
                o.fsync(c);
            }
            // Sistem sonuca durum bilgisi ekler; bu yüzden Android 12 ve üstünde değiştirilebilir olmalı
            int bayrak = PendingIntent.FLAG_UPDATE_CURRENT;
            if (Build.VERSION.SDK_INT >= 31) bayrak |= PendingIntent.FLAG_MUTABLE;
            Intent i = new Intent(eylem).setPackage(ekran.getPackageName());
            o.commit(PendingIntent.getBroadcast(ekran, no, i, bayrak).getIntentSender());
        } catch (Exception e) {
            o.abandon();
            throw e;
        } finally {
            o.close();
        }
    }

    @SuppressWarnings("deprecation")
    private static Intent onayEkrani(Intent i) {
        return Build.VERSION.SDK_INT >= 33
                ? i.getParcelableExtra(Intent.EXTRA_INTENT, Intent.class)
                : (Intent) i.getParcelableExtra(Intent.EXTRA_INTENT);
    }

    // ---------- bildir ----------

    private void gonder(final Asama a, final String m, final int y) {
        ana.post(new Runnable() {
            @Override
            public void run() { bildir(a, m, y); }
        });
    }

    private void bildir(Asama a, String m, int y) {
        if (kapali) return;
        asama = a;
        if (a != Asama.INIYOR) Log.i("Guncelleyici", a + ": " + m);
        dinleyici.degisti(a, m, y);
    }
}

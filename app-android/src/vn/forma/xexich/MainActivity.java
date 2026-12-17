// App Android điều khiển xe xích ESP32-CAM qua Wi-Fi (thay cho trang web, cùng giao thức):
//   lệnh  : WebSocket ws://<xe>/ws — "d <trái> <phải>" 20 lần/giây, "k 0|1" khoá, "f 0|60" đèn, "s" dừng
//   video : MJPEG http://<xe>:81/stream — tự đọc từng khung, mất hình 2,5 s thì tự mở lại
//   xe gửi: "t ms trái phải pin_mV rssi đèn khoá khung"
// Tự cập nhật: nối được xe thì hỏi /app-ver; xe có bản mới hơn → tải /app.apk và cài (Android hỏi xác nhận).
// Tìm xe: mDNS _forma._tcp (Wi-Fi nhà) → IP đã lưu → 192.168.4.1 (Wi-Fi riêng XeXich-CAM).
package vn.forma.xexich;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.*;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.net.wifi.WifiManager;
import android.os.*;
import android.text.InputType;
import android.view.*;
import android.widget.*;

import java.io.*;
import java.net.*;
import java.security.SecureRandom;
import java.util.Base64;

public class MainActivity extends Activity {
  static final int TEAL = 0xFF2FC4B2, BG = 0xFF0E1013, CHIP = 0xAA000000, TXT = 0xFFE8ECF0, DIM = 0xFF9AA4AE, ORANGE = 0xFFFF9F1C;

  SharedPreferences prefs;
  volatile String host = null;
  volatile boolean running;
  final Handler ui = new Handler(Looper.getMainLooper());

  VideoView video;
  Slider left, right;
  TextView status, bat, sig, fps, lockBtn, flashBtn, spdTxt, trimTxt;
  SeekBar spd, trim;
  boolean locked = true, flash = false;
  long lockHold = 0, flashHold = 0;

  Ws ws;
  WifiManager.MulticastLock mlock;
  NsdManager nsd;
  NsdManager.DiscoveryListener disc;

  // ---------------- giao diện ----------------
  @Override protected void onCreate(Bundle b) {
    super.onCreate(b);
    prefs = getSharedPreferences("xe", MODE_PRIVATE);
    getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    hideBars();

    FrameLayout root = new FrameLayout(this);
    root.setBackgroundColor(BG);
    video = new VideoView(this);
    root.addView(video, new FrameLayout.LayoutParams(-1, -1));

    // thanh trên
    LinearLayout top = new LinearLayout(this);
    top.setGravity(Gravity.CENTER_VERTICAL);
    top.setPadding(dp(10), dp(8), dp(10), 0);
    status = chip("Đang tìm xe…", DIM);
    status.setOnClickListener(v -> askHost());
    top.addView(status);
    View sp = new View(this); top.addView(sp, new LinearLayout.LayoutParams(0, 1, 1));
    fps = chip("-- fps", TXT); bat = chip("pin --", TXT); sig = chip("-- dBm", TXT);
    flashBtn = chip("Đèn tắt", TXT); lockBtn = chip("Khoá", ORANGE);
    for (TextView t : new TextView[]{fps, sig, bat, flashBtn, lockBtn}) {
      LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2); lp.leftMargin = dp(6);
      top.addView(t, lp);
    }
    flashBtn.setOnClickListener(v -> setFlash(!flash));
    lockBtn.setOnClickListener(v -> setLock(!locked));
    root.addView(top, new FrameLayout.LayoutParams(-1, -2, Gravity.TOP));

    // 2 cần dọc
    left = new Slider(this, "TRÁI"); right = new Slider(this, "PHẢI");
    FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(dp(120), -1, Gravity.START);
    lp.topMargin = dp(56); lp.bottomMargin = dp(12); lp.leftMargin = dp(16);
    root.addView(left, lp);
    lp = new FrameLayout.LayoutParams(dp(120), -1, Gravity.END);
    lp.topMargin = dp(56); lp.bottomMargin = dp(12); lp.rightMargin = dp(16);
    root.addView(right, lp);

    // tốc độ + bù lệch
    LinearLayout bottom = new LinearLayout(this);
    bottom.setOrientation(LinearLayout.VERTICAL);
    bottom.setBackground(round(CHIP, dp(14)));
    bottom.setPadding(dp(12), dp(4), dp(12), dp(4));
    spd = new SeekBar(this); spd.setMax(70); spd.setProgress(prefs.getInt("spd", 70) - 30);
    trim = new SeekBar(this); trim.setMax(40); trim.setProgress(prefs.getInt("trim", 0) + 20);
    spdTxt = label(); trimTxt = label();
    bottom.addView(row(spdTxt, spd)); bottom.addView(row(trimTxt, trim));
    SeekBar.OnSeekBarChangeListener l = new SeekBar.OnSeekBarChangeListener() {
      public void onProgressChanged(SeekBar s, int p, boolean u) { saveSet(); }
      public void onStartTrackingTouch(SeekBar s) {}
      public void onStopTrackingTouch(SeekBar s) {}
    };
    spd.setOnSeekBarChangeListener(l); trim.setOnSeekBarChangeListener(l);
    trimTxt.setOnLongClickListener(v -> { trim.setProgress(20); return true; });
    saveSet();
    lp = new FrameLayout.LayoutParams(dp(340), -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
    lp.bottomMargin = dp(10);
    root.addView(bottom, lp);

    setContentView(root);
  }

  void hideBars() {
    getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
        | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
  }

  int dp(float v) { return Math.round(v * getResources().getDisplayMetrics().density); }

  android.graphics.drawable.GradientDrawable round(int color, int r) {
    android.graphics.drawable.GradientDrawable g = new android.graphics.drawable.GradientDrawable();
    g.setColor(color); g.setCornerRadius(r); return g;
  }

  TextView chip(String s, int color) {
    TextView t = new TextView(this);
    t.setText(s); t.setTextColor(color); t.setTextSize(15);
    t.setPadding(dp(12), dp(8), dp(12), dp(8));
    t.setBackground(round(CHIP, dp(10)));
    return t;
  }

  TextView label() { TextView t = new TextView(this); t.setTextColor(TXT); t.setTextSize(14); t.setMinWidth(dp(110)); return t; }

  LinearLayout row(TextView t, SeekBar s) {
    LinearLayout r = new LinearLayout(this); r.setGravity(Gravity.CENTER_VERTICAL);
    r.addView(t); r.addView(s, new LinearLayout.LayoutParams(0, dp(36), 1)); return r;
  }

  void saveSet() {
    int s = spd.getProgress() + 30, t = trim.getProgress() - 20;
    spdTxt.setText("Tốc độ " + s + "%");
    trimTxt.setText("Bù lệch " + (t > 0 ? "+" : "") + t);
    prefs.edit().putInt("spd", s).putInt("trim", t).apply();
  }

  void setLock(boolean on) { locked = on; lockHold = SystemClock.uptimeMillis() + 1500; send(on ? "k 1" : "k 0"); showLock(); buzz(30); }
  void setFlash(boolean on) { flash = on; flashHold = SystemClock.uptimeMillis() + 1500; send(on ? "f 60" : "f 0"); showFlash(); }
  void showLock() {
    lockBtn.setText(locked ? "Khoá" : "Mở khoá");
    lockBtn.setTextColor(locked ? 0xFF2A1800 : TXT);
    lockBtn.setBackground(round(locked ? ORANGE : CHIP, dp(10)));
  }
  void showFlash() {
    flashBtn.setText(flash ? "Đèn bật" : "Đèn tắt");
    flashBtn.setTextColor(flash ? 0xFF3A2A00 : TXT);
    flashBtn.setBackground(round(flash ? 0xFFFFE08A : CHIP, dp(10)));
  }

  void buzz(long ms) {
    Vibrator v = (Vibrator) getSystemService(VIBRATOR_SERVICE);
    if (v != null) v.vibrate(VibrationEffect.createOneShot(ms, VibrationEffect.DEFAULT_AMPLITUDE));
  }

  void askHost() {
    EditText e = new EditText(this);
    e.setInputType(InputType.TYPE_CLASS_TEXT);
    e.setText(prefs.getString("host", "192.168.1.151"));
    new AlertDialog.Builder(this).setTitle("Địa chỉ IP của xe").setView(e)
        .setPositiveButton("Kết nối", (d, w) -> { prefs.edit().putString("host", e.getText().toString().trim()).apply(); host = null; restart(); })
        .setNegativeButton("Huỷ", null).show();
  }

  // ---------------- vòng đời ----------------
  Thread finder, sender, cam;

  @Override protected void onResume() { super.onResume(); hideBars(); start(); }
  @Override protected void onPause() { stop(); super.onPause(); }

  void restart() { stop(); start(); }

  void start() {
    running = true;
    showLock(); showFlash();
    WifiManager wm = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
    mlock = wm.createMulticastLock("xe"); mlock.setReferenceCounted(false); mlock.acquire();
    startNsd();
    finder = new Thread(this::findLoop, "find"); finder.start();
    sender = new Thread(this::sendLoop, "send"); sender.start();
    cam = new Thread(this::camLoop, "cam"); cam.start();
  }

  void stop() {
    running = false;
    send("s");
    if (ws != null) ws.close();
    for (Thread t : new Thread[]{finder, sender, cam}) if (t != null) t.interrupt();
    if (nsd != null && disc != null) try { nsd.stopServiceDiscovery(disc); } catch (Exception ignored) {}
    disc = null;
    if (mlock != null) mlock.release();
  }

  // ---------------- tự cập nhật: app mới nằm sẵn trong firmware xe ----------------
  volatile boolean updAsked = false;

  void checkUpdate(String h) {
    if (updAsked) return;
    new Thread(() -> {
      try {
        HttpURLConnection c = (HttpURLConnection) new URL("http://" + h + "/app-ver").openConnection();
        c.setConnectTimeout(2000); c.setReadTimeout(2000);
        int v = Integer.parseInt(new BufferedReader(new InputStreamReader(c.getInputStream())).readLine().trim());
        long mine = getPackageManager().getPackageInfo(getPackageName(), 0).getLongVersionCode();
        if (v > mine && !updAsked) {
          updAsked = true;
          ui.post(() -> new AlertDialog.Builder(this).setTitle("Có app mới")
              .setMessage("Xe đang có app phiên bản " + v + " (máy đang dùng " + mine + "). Cập nhật luôn?")
              .setPositiveButton("Cập nhật", (d, w) -> installFrom(h))
              .setNegativeButton("Để sau", null).show());
        }
      } catch (Exception ignored) {}
    }, "upd").start();
  }

  void installFrom(String h) {
    if (Build.VERSION.SDK_INT >= 26 && !getPackageManager().canRequestPackageInstalls()) {
      Toast.makeText(this, "Cho phép \"Cài ứng dụng không rõ nguồn\" cho app Xe xích rồi bấm lại", Toast.LENGTH_LONG).show();
      updAsked = false;
      startActivity(new android.content.Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
          android.net.Uri.parse("package:" + getPackageName())));
      return;
    }
    Toast.makeText(this, "Đang tải app mới từ xe…", Toast.LENGTH_SHORT).show();
    new Thread(() -> {
      try {
        HttpURLConnection c = (HttpURLConnection) new URL("http://" + h + "/app.apk").openConnection();
        c.setConnectTimeout(3000); c.setReadTimeout(5000);
        android.content.pm.PackageInstaller pi = getPackageManager().getPackageInstaller();
        android.content.pm.PackageInstaller.SessionParams sp =
            new android.content.pm.PackageInstaller.SessionParams(android.content.pm.PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        int id = pi.createSession(sp);
        try (android.content.pm.PackageInstaller.Session ss = pi.openSession(id);
             InputStream in = c.getInputStream(); OutputStream out = ss.openWrite("app", 0, -1)) {
          byte[] b = new byte[16384]; int n;
          while ((n = in.read(b)) > 0) out.write(b, 0, n);
          ss.fsync(out); out.close();
          android.content.Intent it = new android.content.Intent(this, MainActivity.class).setAction("vn.forma.xexich.UPDATE");
          android.app.PendingIntent p = android.app.PendingIntent.getActivity(this, 0, it,
              android.app.PendingIntent.FLAG_UPDATE_CURRENT | android.app.PendingIntent.FLAG_MUTABLE);
          ss.commit(p.getIntentSender());
        }
      } catch (Exception e) {
        ui.post(() -> Toast.makeText(this, "Không tải được app: " + e.getMessage(), Toast.LENGTH_LONG).show());
      }
    }, "install").start();
  }

  @Override protected void onNewIntent(android.content.Intent i) {
    super.onNewIntent(i);
    if (!"vn.forma.xexich.UPDATE".equals(i.getAction())) return;
    int st = i.getIntExtra(android.content.pm.PackageInstaller.EXTRA_STATUS, -999);
    if (st == android.content.pm.PackageInstaller.STATUS_PENDING_USER_ACTION) {
      android.content.Intent confirm = i.getParcelableExtra(android.content.Intent.EXTRA_INTENT);
      if (confirm != null) startActivity(confirm);   // Android hỏi "Cập nhật ứng dụng này?"
    } else if (st != android.content.pm.PackageInstaller.STATUS_SUCCESS) {
      Toast.makeText(this, "Cập nhật không xong: " + i.getStringExtra(android.content.pm.PackageInstaller.EXTRA_STATUS_MESSAGE), Toast.LENGTH_LONG).show();
      updAsked = false;
    }
  }

  void setStatus(String s, int color) { ui.post(() -> { status.setText(s); status.setTextColor(color); }); }

  // ---------------- tìm xe ----------------
  void startNsd() {
    nsd = (NsdManager) getSystemService(NSD_SERVICE);
    disc = new NsdManager.DiscoveryListener() {
      public void onStartDiscoveryFailed(String t, int e) {}
      public void onStopDiscoveryFailed(String t, int e) {}
      public void onDiscoveryStarted(String t) {}
      public void onDiscoveryStopped(String t) {}
      public void onServiceLost(NsdServiceInfo s) {}
      public void onServiceFound(NsdServiceInfo s) {
        nsd.resolveService(s, new NsdManager.ResolveListener() {
          public void onResolveFailed(NsdServiceInfo s, int e) {}
          public void onServiceResolved(NsdServiceInfo s) {
            byte[] type = s.getAttributes().get("type");
            if (type != null && !"xe-tang".equals(new String(type))) return;
            if (host == null && s.getHost() != null) {
              host = s.getHost().getHostAddress();
              prefs.edit().putString("host", host).apply();
            }
          }
        });
      }
    };
    try { nsd.discoverServices("_forma._tcp", NsdManager.PROTOCOL_DNS_SD, disc); } catch (Exception ignored) {}
  }

  static boolean reachable(String h) {
    try (Socket s = new Socket()) { s.connect(new InetSocketAddress(h, 80), 800); return true; } catch (IOException e) { return false; }
  }

  void findLoop() {
    while (running) {
      if (host == null) {
        setStatus("Đang tìm xe…", DIM);
        for (String h : new String[]{prefs.getString("host", null), "xexich.local", "192.168.4.1"}) {
          if (host != null || h == null) continue;
          if (reachable(h)) host = h;
        }
      }
      if (host != null && (ws == null || !ws.open)) {
        setStatus("Đang kết nối " + host + "…", DIM);
        try {
          ws = new Ws(host);
          setStatus(host.equals("192.168.4.1") ? "Wi-Fi XeXich-CAM" : "Wi-Fi nhà · " + host, TEAL);
          ui.post(() -> buzz(40));
          checkUpdate(host);
          String line;
          while (running && (line = ws.read()) != null) onTel(line);
        } catch (IOException e) {
          if (!reachable(host)) host = null;   // đổi mạng → tìm lại
        }
        if (ws != null) ws.close();
        setStatus("Mất kết nối · thử lại", ORANGE);
      }
      SystemClock.sleep(800);
    }
  }

  // ---------------- lệnh ----------------
  void send(String s) {
    Ws w = ws;
    if (w == null || !w.open) return;
    new Thread(() -> { try { w.send(s); } catch (IOException ignored) {} }).start();
  }

  void sendLoop() {
    while (running) {
      Ws w = ws;
      if (w != null && w.open) {
        float k = (spd.getProgress() + 30) / 100f, t = (trim.getProgress() - 20) / 100f;
        int l = Math.round(left.value * k * (t < 0 ? 1 + t : 1) * 100);
        int r = Math.round(right.value * k * (t > 0 ? 1 - t : 1) * 100);
        left.shown = l; right.shown = r;
        try { w.send("d " + l + " " + r); } catch (IOException e) { w.close(); }
      }
      SystemClock.sleep(50);
    }
  }

  void onTel(String t) {
    String[] p = t.trim().split("\\s+");
    if (p.length < 6 || !p[0].equals("t")) return;
    int mv = parse(p[4]), rssi = parse(p[5]);
    int fl = p.length > 6 ? parse(p[6]) : -1, lk = p.length > 7 ? parse(p[7]) : -1;
    ui.post(() -> {
      long now = SystemClock.uptimeMillis();
      bat.setText(mv > 0 ? String.format("pin %.1fV", mv / 1000f) : "pin --");
      bat.setTextColor(mv > 0 && mv < 6800 ? ORANGE : TXT);
      sig.setText(rssi < 0 ? rssi + " dBm" : "-- dBm");
      if (lk >= 0 && now > lockHold && (lk == 1) != locked) { locked = lk == 1; showLock(); }
      if (fl >= 0 && now > flashHold && (fl > 0) != flash) { flash = fl > 0; showFlash(); }
    });
  }

  static int parse(String s) { try { return Integer.parseInt(s); } catch (Exception e) { return 0; } }

  // ---------------- video MJPEG ----------------
  void camLoop() {
    int frames = 0; long t0 = SystemClock.uptimeMillis();
    while (running) {
      String h = host;
      if (h == null || ws == null || !ws.open) { SystemClock.sleep(300); continue; }
      try (Socket s = new Socket()) {
        s.connect(new InetSocketAddress(h, 81), 2000);
        s.setSoTimeout(2500);                 // 2,5 s không có byte nào → mở lại
        s.setTcpNoDelay(true);
        OutputStream o = s.getOutputStream();
        o.write(("GET /stream HTTP/1.1\r\nHost: " + h + "\r\n\r\n").getBytes());
        BufferedInputStream in = new BufferedInputStream(s.getInputStream(), 64 * 1024);
        while (!readLine(in).isEmpty()) {}    // bỏ header HTTP
        byte[] buf = new byte[256 * 1024];
        BitmapFactory.Options opt = new BitmapFactory.Options();
        opt.inMutable = true;
        while (running && h.equals(host)) {
          int len = -1; String line;
          while (!(line = readLine(in)).isEmpty() || len < 0) {
            if (line.regionMatches(true, 0, "Content-Length:", 0, 15)) len = Integer.parseInt(line.substring(15).trim());
          }
          if (len > buf.length) buf = new byte[len];
          int got = 0;
          while (got < len) { int n = in.read(buf, got, len - got); if (n < 0) throw new EOFException(); got += n; }
          Bitmap bm = BitmapFactory.decodeByteArray(buf, 0, len, opt);
          if (bm != null) { opt.inBitmap = null; video.post(bm); frames++; }
          long now = SystemClock.uptimeMillis();
          if (now - t0 >= 1000) {
            int f = frames; frames = 0; t0 = now;
            ui.post(() -> fps.setText(f + " fps"));
          }
        }
      } catch (Exception e) {
        ui.post(() -> fps.setText("mất hình"));
        SystemClock.sleep(500);
      }
    }
  }

  static String readLine(InputStream in) throws IOException {
    StringBuilder sb = new StringBuilder();
    int c;
    while ((c = in.read()) != '\n') { if (c < 0) throw new EOFException(); if (c != '\r') sb.append((char) c); if (sb.length() > 200) break; }
    return sb.toString();
  }

  // ---------------- WebSocket tối giản (text) ----------------
  static class Ws {
    final Socket s; final InputStream in; final OutputStream out; volatile boolean open;
    static final SecureRandom rnd = new SecureRandom();

    Ws(String h) throws IOException {
      s = new Socket();
      s.connect(new InetSocketAddress(h, 80), 2000);
      s.setTcpNoDelay(true);
      s.setSoTimeout(4000);                  // xe gửi "t …" mỗi giây; 4 s im lặng = mất kết nối
      in = new BufferedInputStream(s.getInputStream());
      out = s.getOutputStream();
      byte[] key = new byte[16]; rnd.nextBytes(key);
      out.write(("GET /ws HTTP/1.1\r\nHost: " + h + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
          + "Sec-WebSocket-Key: " + Base64.getEncoder().encodeToString(key) + "\r\nSec-WebSocket-Version: 13\r\n\r\n").getBytes());
      String st = readLine(in);
      if (!st.contains(" 101")) throw new IOException("không bắt tay được: " + st);
      while (!readLine(in).isEmpty()) {}
      open = true;
    }

    synchronized void send(String txt) throws IOException {
      byte[] p = txt.getBytes("UTF-8");
      byte[] m = new byte[4]; rnd.nextBytes(m);
      ByteArrayOutputStream f = new ByteArrayOutputStream(p.length + 8);
      f.write(0x81);
      f.write(0x80 | p.length);              // lệnh luôn < 126 byte
      f.write(m);
      for (int i = 0; i < p.length; i++) f.write(p[i] ^ m[i & 3]);
      out.write(f.toByteArray()); out.flush();
    }

    String read() throws IOException {      // trả khung text tiếp theo, null nếu đóng
      while (true) {
        int b0 = in.read(), b1 = in.read();
        if (b0 < 0 || b1 < 0) return null;
        long len = b1 & 0x7F;
        if (len == 126) len = (in.read() << 8) | in.read();
        else if (len == 127) { len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | in.read(); }
        byte[] d = new byte[(int) len];
        int got = 0; while (got < len) { int n = in.read(d, got, (int) len - got); if (n < 0) return null; got += n; }
        int op = b0 & 0x0F;
        if (op == 8) return null;
        if (op == 9) { synchronized (this) { out.write(new byte[]{(byte) 0x8A, (byte) 0x80, 0, 0, 0, 0}); } continue; }
        if (op == 1) return new String(d, "UTF-8");
      }
    }

    void close() { open = false; try { s.close(); } catch (IOException ignored) {} }
  }

  // ---------------- khung video ----------------
  static class VideoView extends View {
    Bitmap bm; final Paint p = new Paint(Paint.FILTER_BITMAP_FLAG); final Rect dst = new Rect();
    VideoView(Context c) { super(c); }
    void post(Bitmap b) { post(() -> { bm = b; invalidate(); }); }
    @Override protected void onDraw(Canvas c) {
      if (bm == null) return;
      float s = Math.min((float) getWidth() / bm.getWidth(), (float) getHeight() / bm.getHeight());  // vừa màn, không cắt
      int w = Math.round(bm.getWidth() * s), h = Math.round(bm.getHeight() * s);
      dst.set((getWidth() - w) / 2, (getHeight() - h) / 2, (getWidth() + w) / 2, (getHeight() + h) / 2);
      c.drawBitmap(bm, null, dst, p);
    }
  }

  // ---------------- cần dọc (mỗi cần 1 ngón, thả tay về 0) ----------------
  static class Slider extends View {
    volatile float value; volatile int shown; int pid = -1; final String name;
    final Paint track = new Paint(Paint.ANTI_ALIAS_FLAG), knob = new Paint(Paint.ANTI_ALIAS_FLAG), txt = new Paint(Paint.ANTI_ALIAS_FLAG);
    final RectF r = new RectF();
    Slider(Context c, String name) {
      super(c); this.name = name;
      track.setColor(0x99000000); knob.setColor(0xFF3B78B8);
      txt.setColor(Color.WHITE); txt.setTextAlign(Paint.Align.CENTER);
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
      int a = e.getActionMasked(), i = e.getActionIndex();
      if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN) { if (pid < 0) pid = e.getPointerId(i); }
      if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL
          || (a == MotionEvent.ACTION_POINTER_UP && e.getPointerId(i) == pid)) { pid = -1; value = 0; invalidate(); return true; }
      int k = e.findPointerIndex(pid);
      if (k >= 0) {
        float rad = getWidth() / 2f, half = getHeight() / 2f - rad;
        float y = (getHeight() / 2f - e.getY(k)) / half;
        y = Math.max(-1, Math.min(1, y));
        value = Math.abs(y) < 0.08f ? 0 : y;
        invalidate();
      }
      return true;
    }
    @Override protected void onDraw(Canvas c) {
      float w = getWidth(), h = getHeight(), rad = w / 2f;
      r.set(0, 0, w, h); c.drawRoundRect(r, rad, rad, track);
      float cy = h / 2f - value * (h / 2f - rad);
      c.drawCircle(rad, cy, rad - 6, knob);
      txt.setTextSize(rad * 0.55f); c.drawText(String.valueOf(Math.round(value * 100)), rad, cy + rad * 0.2f, txt);
      txt.setTextSize(rad * 0.28f); txt.setAlpha(150); c.drawText(name, rad, h - rad * 0.35f, txt); txt.setAlpha(255);
      if (pid >= 0) postInvalidateOnAnimation();
    }
  }
}

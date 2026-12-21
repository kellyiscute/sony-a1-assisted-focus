package app.alphafocus;

import android.app.Activity;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.hardware.usb.UsbManager;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.io.IOException;
import moe.shizuku.server.IShizukuService;
import rikka.shizuku.Shizuku;
import rikka.sui.Sui;

public final class MainActivity extends Activity {
    private static final int SDK = 10, PERMISSION = 11;
    private static final int AMBER = 0xffffbe51;
    private TextView status, metrics, title, guide;
    private Button primary, stop;
    private Finder finder;
    private Session session;
    private IRoot service;
    private Shizuku.UserServiceArgs args;
    private boolean bound, busy, installed, foreground, permissionRequested;
    private final Shizuku.OnBinderReceivedListener received = () -> {
        if (foreground && !bound && !busy) connect(false);
    };
    private final Shizuku.OnBinderDeadListener died = () -> lost("Shizuku 已停止");
    private final Shizuku.OnRequestPermissionResultListener permission = (request, result) -> {
        if (request != PERMISSION) return;
        if (result == PackageManager.PERMISSION_GRANTED) connect(false);
        else lost("未授权，请在 " + provider() + " 中允许本应用");
    };
    private final ServiceConnection connection = new ServiceConnection() {
        @Override public void onServiceConnected(ComponentName name, IBinder remote) {
            if (isDestroyed() || !bound) return;
            if (!granted()) { lost("授权失效"); return; }
            service = IRoot.Stub.asInterface(remote);
            probe();
        }
        @Override public void onServiceDisconnected(ComponentName name) {
            lost("root 服务已中断");
        }
    };

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        permissionRequested = saved != null && saved.getBoolean("permissionRequested");
        layout();
        args = new Shizuku.UserServiceArgs(new ComponentName(this, RootService.class))
                .daemon(false).processNameSuffix("camera").debuggable(false)
                .version(Payload.VERSION.hashCode() & 0x7fffffff);
        Shizuku.addBinderReceivedListener(received);
        Shizuku.addBinderDeadListener(died);
        Shizuku.addRequestPermissionResultListener(permission);
        idle();
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        state.putBoolean("permissionRequested", permissionRequested);
        super.onSaveInstanceState(state);
    }

    private static String provider() { return Sui.isSui() ? "Sui" : "Shizuku"; }

    @Override protected void onResume() {
        super.onResume();
        foreground = true;
        if (!busy && session == null) {
            if (service == null || !authorized()) connect(false);
            else idle();
        }
    }

    @Override protected void onPause() {
        foreground = false;
        if (session != null) session.stop("离开取景，已停止辅助");
        super.onPause();
    }

    @Override protected void onDestroy() {
        Shizuku.removeBinderReceivedListener(received);
        Shizuku.removeBinderDeadListener(died);
        Shizuku.removeRequestPermissionResultListener(permission);
        unbind();
        super.onDestroy();
    }

    private void unbind() {
        if (!bound) return;
        bound = false;
        try { Shizuku.unbindUserService(args, connection, !busy && session == null); }
        catch (RuntimeException ignored) {}
    }

    boolean authorized() { return foreground && granted(); }

    private boolean granted() {
        try {
            return Shizuku.pingBinder() && Shizuku.getUid() == 0 &&
                    IShizukuService.Stub.asInterface(Shizuku.getBinder()).checkSelfPermission();
        } catch (Exception e) { return false; }
    }

    private void connect(boolean prompt) {
        if (bound && service == null) return;
        try {
            if (!Shizuku.pingBinder()) {
                try {
                    getPackageManager().getApplicationInfo("moe.shizuku.privileged.api", 0);
                    lost("Shizuku 未运行，请通过 root 启动");
                } catch (PackageManager.NameNotFoundException e) {
                    lost("未连接 Shizuku 服务，请检查 Sui 或 Shizuku 13+");
                }
            } else if (Shizuku.getVersion() < 13) lost("请将 " + provider() + " 更新至支持 Shizuku API 13 的版本");
            else if (!IShizukuService.Stub.asInterface(Shizuku.getBinder()).checkSelfPermission()) {
                lost("需要 " + provider() + " 授权");
                if (prompt || !permissionRequested) {
                    permissionRequested = true;
                    Shizuku.requestPermission(PERMISSION);
                }
            } else if (Shizuku.getUid() != 0) {
                lost((Shizuku.getUid() == 2000 ? "ADB 模式 (UID 2000)" : "非 root 模式") +
                        " · 请在 Shizuku 中改用 root 启动");
            } else {
                status("正在绑定 root 服务…");
                primary.setEnabled(false);
                bound = true;
                Shizuku.bindUserService(args, connection);
                primary.postDelayed(() -> {
                    if (bound && service == null) lost("绑定超时，请检查 Shizuku 日志");
                }, 8000);
            }
        } catch (Exception e) { lost("无法连接 Shizuku，请检查授权和版本"); }
    }

    private void lost(String reason) {
        service = null;
        unbind();
        installed = false;
        if (session != null) session.stop(reason);
        else { status(reason); idle(); }
    }

    private void probe() {
        busy = true;
        idle();
        IRoot current = service;
        new Thread(() -> {
            try {
                String details = current.probe();
                runOnUiThread(() -> {
                    busy = false;
                    if (service != current) { idle(); return; }
                    installed = details.startsWith("READY ");
                    if (!installed && !details.startsWith("NEW ")) { lost(details); return; }
                    metrics.setText(details.substring(details.indexOf(' ') + 1));
                    status(installed ? "环境已就绪 · 等待连接" : "已获 root 授权 · 请导入 Sony SDK");
                    idle();
                });
            } catch (Exception e) {
                runOnUiThread(() -> { busy = false; lost("无法检查 root 服务"); });
            }
        }, "probe").start();
    }

    private void action() {
        if (session != null) { session.toggle(); return; }
        if (service == null || !authorized()) { connect(true); return; }
        if (!installed) {
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                    .putExtra(Intent.EXTRA_LOCAL_ONLY, true), SDK);
            return;
        }
        UsbManager usb = getSystemService(UsbManager.class);
        boolean sony = usb != null && usb.getDeviceList().values().stream()
                .anyMatch(device -> device.getVendorId() == 0x054c);
        status((sony ? "已发现 Sony USB" : "系统未报告 Sony USB") + " · 正在尝试 SDK 连接");
        try { session = new Session(this); }
        catch (IOException e) { status("无法创建本地通信通道"); return; }
        guide.setVisibility(View.GONE);
        finder.setVisibility(View.VISIBLE);
        finder.setKeepScreenOn(true);
        metrics.setText("等待首帧…");
        stop.setVisibility(View.VISIBLE);
        stop.setEnabled(true);
        mode(false, false);
        session.start(service);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != SDK || result != RESULT_OK || data == null || data.getData() == null) return;
        IRoot current = service;
        if (current == null) { lost("请重新连接 Shizuku"); return; }
        busy = true;
        status("校验 SDK、安装 Ubuntu 并测试推理…");
        idle();
        new Thread(() -> {
            String reply;
            try {
                if (!IShizukuService.Stub.asInterface(Shizuku.getBinder()).checkSelfPermission() ||
                        Shizuku.getUid() != 0) throw new IOException("授权失效");
                reply = SdkFolder.install(getContentResolver(), data.getData(), current);
            } catch (Exception e) { reply = "导入失败：" + e.getMessage(); }
            String message = reply;
            runOnUiThread(() -> {
                busy = false;
                if (service == current) {
                    installed = message.equals("OK");
                    status(installed ? "Ubuntu 和模型自检通过 · 等待连接" : message);
                }
                idle();
            });
        }, "install").start();
    }

    private void idle() {
        title.setText("α1   /   随行助手");
        guide.setVisibility(View.VISIBLE);
        finder.setVisibility(View.GONE);
        stop.setVisibility(View.GONE);
        primary.setEnabled(!busy);
        primary.setText(busy ? "处理中…" : service == null ? "连接 " + provider() :
                installed ? "连接相机 · 仅取景" : "选择 linux_arm_v8 文件夹");
        guide.setText(installed ?
                "03    连接 α1\n\nUSB 数据线直连 · PC 遥控模式\nAF-C · 跟踪：定点 · 动物眼部识别\n\n默认仅取景。切到后台或锁屏即断开。" :
                "01    Sui 或 root 模式 Shizuku 授权\n\n02    离线安装 Ubuntu 24.04\n\n运行包已内置。请选择本人获授权的 Sony SDK 目录 linux_arm_v8，包含 CrAdapter。文件仅保存在本机。");
    }

    void status(String text) { status.setText(text); }
    void mode(boolean active, boolean enabled) {
        primary.setEnabled(enabled);
        primary.setText(active ? "暂停辅助" : "开始辅助");
    }
    void frame(Finder.Frame frame, boolean active) {
        finder.display(frame, active);
        metrics.setText(frame.stats(active));
    }
    void stopping(String message) {
        status(message == null ? "正在断开…" : message + " · 正在断开");
        finder.display(null, false);
        primary.setEnabled(false);
        stop.setEnabled(false);
    }
    void finished(Session done, String message) {
        if (session != done) return;
        session = null;
        finder.setKeepScreenOn(false);
        finder.display(null, false);
        metrics.setText("");
        status(message);
        idle();
    }

    private int dp(int value) { return Math.round(value * getResources().getDisplayMetrics().density); }
    private TextView label(int size, int color) {
        TextView view = new TextView(this);
        view.setTextSize(size);
        view.setTextColor(color);
        view.setPadding(0, dp(5), 0, dp(5));
        return view;
    }

    private void layout() {
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setBackgroundColor(0xff101416);
        body.setOnApplyWindowInsetsListener((view, window) -> {
            Insets i = window.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            view.setPadding(i.left + dp(16), i.top + dp(8), i.right + dp(16), i.bottom + dp(8));
            return window;
        });
        title = label(18, AMBER);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        body.addView(title);
        status = label(15, 0xfff2f6f7);
        body.addView(status);
        FrameLayout center = new FrameLayout(this);
        ScrollView scroll = new ScrollView(this);
        guide = label(17, 0xffd1dbdf);
        guide.setPadding(dp(8), dp(24), dp(8), dp(24));
        scroll.addView(guide);
        center.addView(scroll);
        finder = new Finder(this);
        center.addView(finder);
        body.addView(center, new LinearLayout.LayoutParams(-1, 0, 1));
        metrics = label(12, 0xffacbec4);
        body.addView(metrics);
        LinearLayout actions = new LinearLayout(this);
        primary = new Button(this);
        primary.setOnClickListener(v -> action());
        primary.setBackgroundTintList(android.content.res.ColorStateList.valueOf(AMBER));
        primary.setTextColor(0xff101416);
        actions.addView(primary, new LinearLayout.LayoutParams(0, dp(58), 1));
        stop = new Button(this);
        stop.setText("停止并断开");
        stop.setOnClickListener(v -> { if (session != null) session.stop(null); });
        actions.addView(stop, new LinearLayout.LayoutParams(-2, dp(58)));
        body.addView(actions);
        setContentView(body);
    }
}

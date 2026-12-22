package app.alphafocus;

import android.app.Activity;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.RectF;
import android.hardware.usb.UsbManager;
import android.text.InputType;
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
    private TextView status, metrics, title, guide, inference;
    private ScrollView setup;
    private RadioGroup models;
    private WildlifeModel selected;
    private boolean useGpu, autoCapture;
    private final Runnable gpuTick = new Runnable() {
        @Override public void run() {
            idle();
            if (useGpu && foreground && session == null && Gpu.state() == Gpu.State.PREPARING)
                inference.postDelayed(this, 250);
        }
    };
    private final Runnable gpuChanged = () -> {
        inference.removeCallbacks(gpuTick);
        gpuTick.run();
    };
    private Button primary, stop, snap;
    private Drawable buttonBackground;
    private Bar progressBar;
    private Finder finder;
    private LinearLayout networkBox;
    private EditText cameraIp, cameraUser, cameraPassword;
    private TextView pinned;
    private Button forget;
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
        selected = WildlifeModel.find(getPreferences(MODE_PRIVATE).getString("model", ""));
        if (selected == null) selected = WildlifeModel.YOLO11;
        useGpu = getPreferences(MODE_PRIVATE).getBoolean("gpu", false);
        autoCapture = getPreferences(MODE_PRIVATE).getBoolean("autoCapture", false);
        layout();
        Gpu.observe(gpuChanged);
        Gpu.select(this, useGpu ? selected : null);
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
        gpuChanged.run();
        if (!busy && session == null) {
            if (service == null || !authorized()) connect(false);
            else idle();
        }
    }

    @Override protected void onPause() {
        foreground = false;
        saveLink();
        if (session != null) session.stop("离开取景，已停止辅助");
        super.onPause();
    }

    @Override protected void onDestroy() {
        Gpu.remove(gpuChanged);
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
        if (session != null) return;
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
        if (useGpu && Gpu.state() != Gpu.State.READY) {
            if (Gpu.state() == Gpu.State.FAILED || Gpu.state() == Gpu.State.CANCELLED) Gpu.select(this, selected);
            return;
        }
        saveLink();
        CameraLink link = CameraLink.load(this);
        String problem = link.problem();
        if (problem != null) { status(problem); return; }
        if (link.network) {
            status("Wi-Fi · PTP-IP · " + (link.ip.isEmpty() ? "正在搜索 ILCE-1" : "正在连接 " + link.ip) +
                    " · 首次连接可能需在机身上确认");
        } else {
            UsbManager usb = getSystemService(UsbManager.class);
            boolean sony = usb != null && usb.getDeviceList().values().stream()
                    .anyMatch(device -> device.getVendorId() == 0x054c);
            status((sony ? "已发现 Sony USB" : "系统未报告 Sony USB") + " · 正在尝试 SDK 连接");
        }
        try { session = new Session(this, useGpu, link, autoCapture); }
        catch (IOException e) { status("无法创建本地通信通道"); return; }
        title.setText((useGpu ? "GPU · Vulkan" : "CPU") + (link.network ? " · Wi-Fi" : "") + "   /   " + selected.title);
        setup.setVisibility(View.GONE);
        finder.setVisibility(View.VISIBLE);
        finder.setKeepScreenOn(true);
        metrics.setText("等待首帧…");
        stop.setText("停止并断开");
        stop.setVisibility(View.VISIBLE);
        stop.setEnabled(true);
        snap.setText(autoCapture ? "预拍 · 自动开" : "预拍");
        snap.setVisibility(View.VISIBLE);
        snap.setEnabled(true);
        mode(false, false);
        session.start(service, selected);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != SDK || result != RESULT_OK || data == null || data.getData() == null) return;
        IRoot current = service;
        if (current == null) { lost("请重新连接 Shizuku"); return; }
        busy = true;
        status("校验 SDK、安装 Ubuntu 并依次自检三个模型…");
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
        if (session != null) return;
        title.setText("α1   /   随行助手");
        setup.setVisibility(View.VISIBLE);
        for (int i = 0; i < models.getChildCount(); i++) models.getChildAt(i).setEnabled(!busy);
        finder.setVisibility(View.GONE);
        snap.setVisibility(View.GONE);
        Gpu.State gpu = useGpu ? Gpu.state() : Gpu.State.OFF;
        boolean preparing = gpu == Gpu.State.PREPARING;
        stop.setText("取消 GPU 准备");
        stop.setEnabled(true);
        stop.setVisibility(preparing ? View.VISIBLE : View.GONE);
        boolean retry = installed && (gpu == Gpu.State.FAILED || gpu == Gpu.State.CANCELLED);
        boolean blocked = installed && useGpu && gpu != Gpu.State.READY && !retry;
        primary.setEnabled(!busy && !blocked);
        primary.setText(busy ? "处理中…" : service == null ? "连接 " + provider() :
                blocked ? "等待 GPU 就绪…" : retry ? "重新准备 GPU" :
                installed ? "连接相机 · 仅取景" : "选择 linux_arm_v8 文件夹");
        if (blocked && preparing && !busy && service != null) {
            primary.setBackgroundTintList(null);
            primary.setBackground(progressBar);
            progressBar.set(Gpu.fraction());
            primary.setText(Gpu.bar());
        } else if (primary.getBackground() != buttonBackground) {
            primary.setBackground(buttonBackground);
            primary.setBackgroundTintList(android.content.res.ColorStateList.valueOf(AMBER));
        }
        inference.setText(!useGpu ? "CPU · 连接时加载，沿用 Ubuntu 推理" :
                gpu == Gpu.State.READY ? "GPU 已就绪 · Vulkan 已预热" + Gpu.readyNote() + "\nJPEG 解码和前后处理仍用 CPU" :
                gpu == Gpu.State.SESSION ? "等待上次 GPU 会话结束，可切回 CPU" :
                gpu == Gpu.State.FAILED ? "GPU 加载或推理失败 · 可点「重新准备 GPU」或切回 CPU" :
                gpu == Gpu.State.CANCELLED ? "GPU 准备已取消 · 可点「重新准备 GPU」或切回 CPU" :
                Gpu.describe() + "\n可随时取消，或切回 CPU");
        guide.setText(installed ?
                (CameraLink.prefs(this).getBoolean("network", false) ? "Wi-Fi · PTP-IP · PC 遥控模式" : "USB 数据线直连 · PC 遥控模式") +
                "\nAF-C · 跟踪：定点 · 动物眼部识别\n\n默认仅取景。切到后台或锁屏即断开。" +
                "\n取景中按「预拍」或音量键，保存前 2 秒 + 后 1 秒的取景画面到相册 DCIM/AlphaFocus。" :
                "请先授权 Sui 或 root 模式 Shizuku。\n\n首次安装或升级后，请选择本人获授权的 Sony SDK 目录 linux_arm_v8，包含 CrAdapter。无需联网，旧环境保留。");
    }

    void status(String text) { status.setText(text); }

    /** 预拍状态（主线程）。保存完成时另弹一个提示，免得被后续状态覆盖后看不到。 */
    void captured(String text) {
        if (isDestroyed()) return;
        status(text);
        if (text.startsWith("预拍已保存") || text.startsWith("手机剩余空间不足"))
            Toast.makeText(this, text, Toast.LENGTH_LONG).show();
    }

    @Override public boolean onKeyDown(int code, KeyEvent event) {
        if (session != null && (code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN)) {
            if (event.getRepeatCount() == 0) session.capture("音量键");
            return true;    // 取景中音量键只用来预拍，不调音量
        }
        return super.onKeyDown(code, event);
    }

    @Override public boolean onKeyUp(int code, KeyEvent event) {
        if (session != null && (code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN))
            return true;
        return super.onKeyUp(code, event);
    }
    void fingerprint(String print) {
        android.content.SharedPreferences prefs = CameraLink.prefs(this);
        if (!prefs.getString("fingerprint", "").isEmpty()) return;
        prefs.edit().putString("fingerprint", print).apply();
        showPin();
        status("已记住相机 SSH 指纹 " + CameraLink.shortPrint(print) + " · 请与机身显示核对");
    }

    private void saveLink() {
        if (cameraIp == null) return;
        CameraLink.prefs(this).edit().putString("ip", cameraIp.getText().toString().trim())
                .putString("user", cameraUser.getText().toString())
                .putString("password", cameraPassword.getText().toString()).apply();
    }

    private void showPin() {
        String print = CameraLink.prefs(this).getString("fingerprint", "");
        pinned.setText(print.isEmpty() ? "首次 Wi-Fi 连接成功后记住相机 SSH 指纹（仅开启访问认证时）" :
                "已记住相机 SSH 指纹 " + CameraLink.shortPrint(print) + " · 指纹变化会拒绝连接");
        forget.setVisibility(print.isEmpty() ? View.GONE : View.VISIBLE);
    }

    private EditText field(String hint, int type, String value) {
        EditText edit = new EditText(this);
        edit.setHint(hint);
        edit.setSingleLine(true);
        edit.setInputType(type);
        edit.setTextSize(15);
        edit.setTextColor(0xfff2f6f7);
        edit.setHintTextColor(0xff7d8e94);
        edit.setBackgroundTintList(android.content.res.ColorStateList.valueOf(AMBER));
        edit.setText(value);
        networkBox.addView(edit, new LinearLayout.LayoutParams(-1, -2));
        return edit;
    }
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
        snap.setEnabled(false);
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
        setup = new ScrollView(this);
        LinearLayout options = new LinearLayout(this);
        options.setOrientation(LinearLayout.VERTICAL);
        TextView compute = label(16, AMBER);
        compute.setText("推理设备 · 自动记住选择");
        options.addView(compute);
        RadioGroup backends = new RadioGroup(this);
        backends.setOrientation(LinearLayout.HORIZONTAL);
        for (boolean gpu : new boolean[]{false, true}) {
            RadioButton button = new RadioButton(this);
            button.setId(View.generateViewId());
            button.setTag(gpu);
            button.setText(gpu ? "GPU · Vulkan" : "CPU · 默认");
            button.setButtonTintList(android.content.res.ColorStateList.valueOf(AMBER));
            backends.addView(button, new RadioGroup.LayoutParams(0, dp(48), 1));
            if (gpu == useGpu) backends.check(button.getId());
        }
        backends.setOnCheckedChangeListener((group, id) -> {
            useGpu = (boolean) group.findViewById(id).getTag();
            getPreferences(MODE_PRIVATE).edit().putBoolean("gpu", useGpu).apply();
            Gpu.select(this, useGpu ? selected : null);
        });
        options.addView(backends);
        inference = label(14, 0xffd1dbdf);
        options.addView(inference);
        TextView linkHeading = label(16, AMBER);
        linkHeading.setText("相机连接 · 自动记住选择");
        options.addView(linkHeading);
        RadioGroup links = new RadioGroup(this);
        links.setOrientation(LinearLayout.HORIZONTAL);
        boolean network = CameraLink.prefs(this).getBoolean("network", false);
        for (boolean wifi : new boolean[]{false, true}) {
            RadioButton button = new RadioButton(this);
            button.setId(View.generateViewId());
            button.setTag(wifi);
            button.setText(wifi ? "Wi-Fi · PTP-IP" : "USB · 默认");
            button.setButtonTintList(android.content.res.ColorStateList.valueOf(AMBER));
            links.addView(button, new RadioGroup.LayoutParams(0, dp(48), 1));
            if (wifi == network) links.check(button.getId());
        }
        options.addView(links);
        networkBox = new LinearLayout(this);
        networkBox.setOrientation(LinearLayout.VERTICAL);
        CameraLink saved = CameraLink.load(this);
        cameraIp = field("相机 IP（留空则自动搜索）", InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI, saved.ip);
        cameraUser = field("访问认证用户名（未开启则留空）",
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS, saved.user);
        cameraPassword = field("访问认证密码", InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD,
                saved.password);
        pinned = label(13, 0xffacbec4);
        networkBox.addView(pinned);
        forget = new Button(this);
        forget.setText("清除记住的相机指纹");
        forget.setOnClickListener(v -> {
            CameraLink.prefs(this).edit().remove("fingerprint").apply();
            showPin();
            status("已清除相机指纹 · 下次连接会重新记住");
        });
        networkBox.addView(forget, new LinearLayout.LayoutParams(-2, dp(48)));
        TextView networkHint = label(13, 0xffacbec4);
        networkHint.setText("推荐：手机开热点，机身「PC 遥控功能」开启，连接方式选「Wi-Fi 接入点」连到手机热点，" +
                "再把机身网络信息里的 IP 填到上面；热点下自动搜索可能找不到。开启访问认证时，用户名和密码见机身「访问认证信息」。" +
                "实时取景帧率通常低于 USB。");
        networkBox.addView(networkHint);
        networkBox.setVisibility(network ? View.VISIBLE : View.GONE);
        showPin();
        links.setOnCheckedChangeListener((group, id) -> {
            boolean wifi = (boolean) group.findViewById(id).getTag();
            CameraLink.prefs(this).edit().putBoolean("network", wifi).apply();
            networkBox.setVisibility(wifi ? View.VISIBLE : View.GONE);
            idle();
        });
        options.addView(networkBox);
        TextView heading = label(16, AMBER);
        heading.setText("离线识别模型 · 停止并断开后可切换");
        options.addView(heading);
        models = new RadioGroup(this);
        for (WildlifeModel model : WildlifeModel.values()) {
            RadioButton button = new RadioButton(this);
            button.setId(View.generateViewId());
            button.setTag(model);
            button.setText(model.title + "\n" + model.detail);
            button.setTextSize(15);
            button.setPadding(dp(8), dp(10), dp(4), dp(10));
            button.setButtonTintList(android.content.res.ColorStateList.valueOf(AMBER));
            models.addView(button, new RadioGroup.LayoutParams(-1, -2));
            if (model == selected) models.check(button.getId());
        }
        models.setOnCheckedChangeListener((group, id) -> {
            selected = (WildlifeModel) group.findViewById(id).getTag();
            getPreferences(MODE_PRIVATE).edit().putString("model", selected.id).apply();
            if (useGpu) Gpu.select(this, selected);
        });
        options.addView(models);
        TextView captureHeading = label(16, AMBER);
        captureHeading.setText("取景预拍 · 自动记住选择");
        options.addView(captureHeading);
        CheckBox auto = new CheckBox(this);
        auto.setText("检测到跟随的动物突然动作时自动预拍\n只在「开始辅助」后生效；相机快速摇动也可能触发，每次至少间隔 4 秒");
        auto.setTextSize(15);
        auto.setTextColor(0xfff2f6f7);
        auto.setButtonTintList(android.content.res.ColorStateList.valueOf(AMBER));
        auto.setPadding(dp(8), dp(10), dp(4), dp(10));
        auto.setChecked(autoCapture);
        auto.setOnCheckedChangeListener((view, checked) -> {
            autoCapture = checked;
            getPreferences(MODE_PRIVATE).edit().putBoolean("autoCapture", checked).apply();
        });
        options.addView(auto);
        TextView captureHint = label(14, 0xffacbec4);
        captureHint.setText("预拍保存的是取景画面（约 1024 像素宽），不是机身拍的照片；每段约 90 张 JPEG，约 10–25 MB。");
        options.addView(captureHint);
        TextView hint = label(14, 0xffacbec4);
        hint.setText("自动记住选择。所有动物均可选点，不优先某个物种。动物框不是眼睛位置。");
        options.addView(hint);
        guide = label(16, 0xffd1dbdf);
        guide.setPadding(0, dp(20), 0, dp(16));
        options.addView(guide);
        setup.addView(options);
        center.addView(setup);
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
        buttonBackground = primary.getBackground();
        progressBar = new Bar(dp(4), dp(6), dp(4));
        actions.addView(primary, new LinearLayout.LayoutParams(0, dp(58), 1));
        snap = new Button(this);
        snap.setText("预拍");
        snap.setOnClickListener(v -> { if (session != null) session.capture("按钮"); });
        snap.setVisibility(View.GONE);
        actions.addView(snap, new LinearLayout.LayoutParams(-2, dp(58)));
        stop = new Button(this);
        stop.setText("停止并断开");
        stop.setOnClickListener(v -> {
            if (session != null) session.stop(null);
            else Gpu.abort();
        });
        actions.addView(stop, new LinearLayout.LayoutParams(-2, dp(58)));
        body.addView(actions);
        setContentView(body);
    }

    private static final class Bar extends Drawable {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF box = new RectF();
        private final float inset, gap, radius;
        private float fraction;

        Bar(float inset, float gap, float radius) {
            this.inset = inset;
            this.gap = gap;
            this.radius = radius;
        }

        void set(float value) {
            value = Math.max(0, Math.min(1, value));
            if (value != fraction) {
                fraction = value;
                invalidateSelf();
            }
        }

        @Override public void draw(Canvas canvas) {
            box.set(getBounds());
            box.inset(inset, gap);
            paint.setColor(0xffb8c2c6);
            canvas.drawRoundRect(box, radius, radius, paint);
            if (fraction <= 0) return;
            canvas.save();
            canvas.clipRect(box.left, box.top, box.left + box.width() * fraction, box.bottom);
            paint.setColor(AMBER);
            canvas.drawRoundRect(box, radius, radius, paint);
            canvas.restore();
        }

        @Override public void setAlpha(int alpha) {}
        @Override public void setColorFilter(ColorFilter filter) {}
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }
}

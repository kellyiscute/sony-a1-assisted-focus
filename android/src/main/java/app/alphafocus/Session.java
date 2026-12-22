package app.alphafocus;

import android.os.*;
import android.system.Os;
import android.system.OsConstants;
import java.io.*;
import java.util.concurrent.atomic.AtomicReference;

final class Session {
    private final MainActivity ui;
    private final ParcelFileDescriptor[] control = ParcelFileDescriptor.createSocketPair();
    private final ParcelFileDescriptor[] preview;
    private final ParcelFileDescriptor[] gpu;
    private final CameraLink link;
    private final PreCapture capture;
    private final AtomicReference<Finder.Frame> latest = new AtomicReference<>();
    private final Handler main = new Handler(Looper.getMainLooper());
    private final long started = SystemClock.uptimeMillis();
    private long heartbeat, lastFrame;
    private boolean active, waiting, stopped;
    private String stopMessage;

    Session(MainActivity ui, boolean useGpu, CameraLink link, boolean autoCapture) throws IOException {
        this.ui = ui;
        this.link = link;
        this.capture = new PreCapture(ui.getContentResolver(), autoCapture, ui::captured);
        ParcelFileDescriptor[] sockets = null;
        try {
            sockets = ParcelFileDescriptor.createSocketPair();
            gpu = useGpu ? ParcelFileDescriptor.createSocketPair() : null;
            preview = sockets;
        } catch (IOException e) {
            for (ParcelFileDescriptor fd : control) RootService.close(fd);
            if (sockets != null) for (ParcelFileDescriptor fd : sockets) RootService.close(fd);
            throw e;
        }
    }

    void start(IRoot service, WildlifeModel model) {
        if (gpu != null) Gpu.attach(gpu[0]);
        new Thread(() -> {
            try (InputStream in = new ParcelFileDescriptor.AutoCloseInputStream(control[0])) {
                int c;
                while ((c = in.read()) != -1) {
                    if (c == 'K') {
                        String print = fingerprint(in);
                        if (print == null) break;
                        main.post(() -> ui.fingerprint(print));
                        continue;
                    }
                    int code = c;
                    main.post(() -> received(code));
                }
            } catch (IOException ignored) {}
        }, "status").start();
        new Thread(() -> {
            try (DataInputStream in = new DataInputStream(new BufferedInputStream(
                    new ParcelFileDescriptor.AutoCloseInputStream(preview[0])))) {
                while (true) {
                    Finder.Frame frame = new Finder.Frame(in);
                    capture.add(frame);
                    latest.set(frame);
                }
            } catch (EOFException ignored) {
            } catch (IOException e) {
                main.post(() -> stop("取景通道中断"));
            } finally {
                capture.finish();      // 正在收集的预拍按已有帧保存
            }
        }, "jpeg").start();
        new Thread(() -> {
            String result;
            try {
                result = service.run(control[1], preview[1], model.id, gpu == null ? null : gpu[1],
                        link.environment());
            } catch (Exception e) {
                result = "Shizuku 服务中断，请检查机身";
            } finally {
                RootService.close(control[1]);
                RootService.close(preview[1]);
                if (gpu != null) RootService.close(gpu[1]);
            }
            String message = result;
            main.post(() -> {
                stopped = true;
                ui.finished(this, stopMessage == null ? message : stopMessage + " · " + message);
            });
        }, "camera").start();
        tick();
    }

    private static String fingerprint(InputStream in) throws IOException {
        int length = 0, c;
        while ((c = in.read()) >= '0' && c <= '9' && length <= 2048) length = length * 10 + c - '0';
        if (c != ':' || length == 0 || length > 2048) return null;
        byte[] data = new byte[length];
        for (int read = 0; read < length; ) {
            int n = in.read(data, read, length - read);
            if (n < 0) return null;
            read += n;
        }
        String print = new String(data, java.nio.charset.StandardCharsets.US_ASCII);
        return CameraLink.validFingerprint(print) ? print : null;
    }

    private void received(int code) {
        if (stopped) return;
        if (code == 'W') ui.status(link.ip.isEmpty() ? "正在通过 Wi-Fi 搜索 ILCE-1…" : "正在连接 " + link.ip + "…");
        if (code == 'U') ui.status("Ubuntu 可访问 Sony USB · 等待 SDK 连接");
        if (code == 'D') ui.status("已发现 Sony 054c · 无法确认 USB 读写权限");
        if (code == 'N') ui.status("Ubuntu 未枚举到 Sony 054c · 正在尝试 SDK");
        if (code == 'C') ui.status((link.network ? "Wi-Fi " : "") + "SDK 已连接 · 等待首帧");
        if (code == 'L') stop("取景中断");
        if (code == 'A' || code == 'P' || code == 'F') {
            boolean wasActive = active;
            waiting = false;
            active = code == 'A';
            if (lastFrame != 0) {
                ui.mode(active, true);
                ui.status(code == 'F' ? "AF 写入失败 · 已暂停，请检查机身模式" :
                        active ? (gpu == null ? "CPU" : "GPU · Vulkan") + " 辅助中 · 黄框和十字仅为建议" :
                        wasActive ? "已暂停发令 · 可停止断开" : "仅取景 · 等待新鲜画面");
            }
        }
    }

    private boolean send(char command) {
        try {
            return Os.write(control[0].getFileDescriptor(), new byte[]{(byte)command}, 0, 1) == 1;
        } catch (Exception e) {
            return false;
        }
    }

    /** 手动预拍（按钮 / 音量键）。 */
    void capture(String why) {
        if (stopped) return;
        if (lastFrame == 0) { ui.captured("还没有画面，收到首帧后才能预拍"); return; }
        capture.trigger(why);
    }

    void toggle() {
        if (stopped || waiting || lastFrame == 0) return;
        if (!active && SystemClock.uptimeMillis() - lastFrame >= 500) return;
        waiting = true;
        ui.mode(active, false);
        if (!send(active ? 'P' : 'A')) stop("控制中断");
    }

    private void tick() {
        if (stopped) return;
        long now = SystemClock.uptimeMillis();
        if (now - heartbeat >= 250) {
            if (!ui.authorized()) { stop("授权失效"); return; }
            if (!send('H')) { stop("控制中断"); return; }
            heartbeat = now;
        }
        Finder.Frame f = latest.getAndSet(null);
        if (f != null && now - f.time < 750) {
            if (lastFrame == 0) {
                ui.status("已收到首帧 · 仅取景");
                ui.mode(false, true);
            }
            lastFrame = f.time;
            ui.frame(f, active);
        }
        if ((lastFrame != 0 && now - lastFrame > (link.network ? 1500 : 900)) ||
                (lastFrame == 0 && now - started > (link.network ? 50000 : 18000))) {
            stop(lastFrame == 0 ? "等待首帧超时" : "画面过期");
            return;
        }
        main.postDelayed(this::tick, 32);
    }

    void stop(String message) {
        if (stopped) return;
        stopped = true;
        stopMessage = message;
        ui.stopping(message);
        send('Q');
        for (ParcelFileDescriptor p : new ParcelFileDescriptor[]{control[0], preview[0]}) {
            try { Os.shutdown(p.getFileDescriptor(), OsConstants.SHUT_RDWR); } catch (Exception ignored) {}
            RootService.close(p);
        }
    }
}

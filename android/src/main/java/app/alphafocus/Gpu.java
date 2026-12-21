package app.alphafocus;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.zip.ZipInputStream;

final class Gpu {
    enum State { OFF, PREPARING, READY, SESSION, FAILED, CANCELLED }

    private static final String[] STEPS = {
        "解压模型文件", "初始化 Vulkan 设备", "读取网络结构", "读取权重并创建 GPU 管线", "预热推理", "保存着色器缓存"
    };
    private static final Handler main = new Handler(Looper.getMainLooper());
    private static final ExecutorService worker = Executors.newSingleThreadExecutor();
    private static final long[] progress = new long[4];
    private static WildlifeModel selected, loaded;
    private static volatile int generation;
    private static volatile boolean linked;
    private static volatile long started, estimate, took;
    private static volatile boolean reused;
    private static volatile int step;
    private static State state = State.OFF;
    private static long network;
    private static Runnable listener;

    private static native long load(String model, String prefix, String cache);
    private static native void progress(long[] out);
    private static native void cancel();
    private static native boolean serve(long handle, int fd);
    private static native void release(long handle);

    static State state() { return state; }
    static void observe(Runnable changed) { listener = changed; }
    static void remove(Runnable changed) { if (listener == changed) listener = null; }

    private static void update(State next) {
        state = next;
        if (listener != null) listener.run();
    }

    static void select(Context context, WildlifeModel model) {
        if (selected == model && state != State.FAILED && state != State.CANCELLED) return;
        selected = model;
        int ticket = ++generation;
        stop();
        update(model == null ? State.OFF : State.PREPARING);
        Context app = context.getApplicationContext();
        worker.execute(() -> {
            if (ticket != generation) return;
            reused = network != 0 && loaded == model;
            if (!reused) {
                discard();
                if (model == null) return;
                prepare(app, model, ticket);
            }
            State result = network != 0 ? State.READY : State.FAILED;
            main.post(() -> { if (ticket == generation) update(result); });
        });
    }

    static void abort() {
        if (state != State.PREPARING) return;
        ++generation;
        stop();
        update(State.CANCELLED);
    }

    private static void stop() {
        if (linked) cancel();
    }

    private static void discard() {
        if (network != 0) release(network);
        network = 0;
        loaded = null;
    }

    private static SharedPreferences timings(Context app) {
        return app.getSharedPreferences("gpu", Context.MODE_PRIVATE);
    }

    private static void prepare(Context app, WildlifeModel model, int ticket) {
        File cache = new File(app.getFilesDir(), "gpu/" + model.id + ".cache");
        String key = model.id + (cache.isFile() ? ".cached" : ".fresh");
        estimate = timings(app).getLong(key, 0);
        started = SystemClock.uptimeMillis();
        step = 0;
        String prefix = "opt/af/models/" + (model == WildlifeModel.YOLO11 ? "yolo11n" : model.id) + "_416.ncnn";
        File dir = app.getCacheDir();
        File param = new File(dir, prefix + ".param");
        File weights = new File(dir, prefix + ".bin");
        try {
            Files.deleteIfExists(param.toPath());
            Files.deleteIfExists(weights.toPath());
            Files.createDirectories(cache.getParentFile().toPath());
            try (ZipInputStream zip = new ZipInputStream(app.getAssets().open("ubuntu.zip"))) {
                int found = 0;
                for (Entry entry : Payload.RUNTIME) {
                    if (ticket != generation) return;
                    if (!entry.name.equals(zip.getNextEntry().getName())) throw new IOException();
                    if (entry.name.equals(prefix + ".param") || entry.name.equals(prefix + ".bin")) {
                        entry.extract(dir, zip);
                        if (++found == 2) break;
                    }
                }
                if (found != 2) throw new IOException();
            }
            System.loadLibrary("afgpu");
            linked = true;
            if (ticket != generation) return;
            step = 1;
            network = load(model.id, new File(dir, prefix).getPath(), cache.getPath());
            if (network != 0) {
                loaded = model;
                took = SystemClock.uptimeMillis() - started;
                timings(app).edit().putLong(key, took).apply();
            }
        } catch (Exception | LinkageError e) {
            network = 0;
        } finally {
            param.delete();
            weights.delete();
            step = -1;
        }
    }

    static String readyNote() {
        return reused ? " · 沿用已加载的模型" : String.format(Locale.ROOT, " · 本次准备 %.1f 秒", took / 1000f);
    }

    static String describe() {
        if (state != State.PREPARING) return null;
        int current = step;
        long elapsed = started == 0 || current < 0 ? 0 : SystemClock.uptimeMillis() - started;
        String detail = "";
        if (current >= 1 && linked) {
            synchronized (progress) {
                progress(progress);
                current = (int) progress[0];
                if (current == 3 && progress[2] > 0)
                    detail = String.format(Locale.ROOT, " %.1f / %.1f MB", progress[1] / 1048576f, progress[2] / 1048576f);
                if (current == 4) detail = " " + progress[1] + " / " + progress[2];
            }
            current = Math.max(1, Math.min(current, STEPS.length - 1));
        }
        current = Math.max(0, current);
        StringBuilder text = new StringBuilder(String.format(Locale.ROOT, "GPU 准备中 · 已用 %d 秒\n%s %s%s",
                elapsed / 1000, current < 5 ? "第 " + (current + 1) + "/5 步" : "收尾", STEPS[current], detail));
        long last = estimate;
        if (last <= 0) text.append("\n本机首次准备此模型，暂无预计时间");
        else if (elapsed <= last) text.append(String.format(Locale.ROOT, "\n预计还需约 %d 秒（上次共 %d 秒）",
                (last - elapsed + 999) / 1000, (last + 500) / 1000));
        else text.append(String.format(Locale.ROOT, "\n已超过上次用时 %d 秒", (last + 500) / 1000));
        return text.toString();
    }

    static void attach(ParcelFileDescriptor socket) {
        int ticket = generation;
        update(State.SESSION);
        worker.execute(() -> {
            boolean ok;
            try {
                ok = ticket == generation && network != 0 && serve(network, socket.getFd());
            } finally {
                RootService.close(socket);
            }
            if (!ok) discard();
            main.post(() -> {
                if (ticket == generation) update(ok ? State.READY : State.FAILED);
            });
        });
    }
}

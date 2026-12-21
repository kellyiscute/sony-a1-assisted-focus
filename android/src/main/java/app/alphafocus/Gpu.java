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
    private static volatile long[] curve;
    private static volatile boolean reused;
    private static volatile int step;
    private static State state = State.OFF;
    private static long network;
    private static Runnable listener;

    private static native long load(String model, String prefix, String cache);
    private static native void progress(long[] out);
    private static native void cancel();
    private static native long[] profile();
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
        curve = parse(timings(app).getString(key + ".curve", ""));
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
            long offset = SystemClock.uptimeMillis() - started;
            network = load(model.id, new File(dir, prefix).getPath(), cache.getPath());
            if (network != 0) {
                loaded = model;
                took = SystemClock.uptimeMillis() - started;
                StringBuilder points = new StringBuilder("0:0");
                long[] measured = profile();
                for (int i = 0; measured != null && i + 1 < measured.length; i += 2)
                    points.append(',').append(offset + measured[i]).append(':').append(measured[i + 1]);
                points.append(',').append(took).append(":1000");
                timings(app).edit().putLong(key, took).putString(key + ".curve", points.toString()).apply();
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

    private static long[] parse(String text) {
        if (text.isEmpty()) return null;
        String[] parts = text.split(",");
        long[] out = new long[parts.length * 2];
        try {
            for (int i = 0; i < parts.length; i++) {
                String[] pair = parts[i].split(":");
                out[2 * i] = Long.parseLong(pair[0]);
                out[2 * i + 1] = Long.parseLong(pair[1]);
                if (i > 0 && (out[2 * i] < out[2 * i - 2] || out[2 * i + 1] < out[2 * i - 1])) return null;
            }
        } catch (RuntimeException e) {
            return null;
        }
        return parts.length >= 2 && out[out.length - 2] > 0 ? out : null;
    }

    private static final class Snapshot {
        int stage;
        long work, elapsed;
        String detail = "";
    }

    private static Snapshot sample() {
        Snapshot now = new Snapshot();
        int current = step;
        now.elapsed = started == 0 || current < 0 ? 0 : SystemClock.uptimeMillis() - started;
        if (current >= 1 && linked) {
            synchronized (progress) {
                progress(progress);
                current = (int) progress[0];
                now.work = progress[3];
                if (current == 3 && progress[2] > 0)
                    now.detail = String.format(Locale.ROOT, " %.1f / %.1f MB", progress[1] / 1048576f, progress[2] / 1048576f);
                if (current == 4) now.detail = " " + progress[1] + " / " + progress[2];
            }
            current = Math.max(1, Math.min(current, STEPS.length));
        }
        now.stage = Math.max(0, current);
        return now;
    }

    static float fraction() {
        if (state != State.PREPARING) return 0;
        Snapshot now = sample();
        long[] points = curve;
        if (points == null) return now.work / 1000f;
        long total = points[points.length - 2];
        for (int i = 2; i < points.length; i += 2) {
            if (now.work > points[i + 1]) continue;
            long w0 = points[i - 1], w1 = points[i + 1], t0 = points[i - 2], t1 = points[i];
            float t = w1 == w0 ? t1 : t0 + (t1 - t0) * (float) (now.work - w0) / (w1 - w0);
            return Math.min(1f, t / total);
        }
        return 1f;
    }

    static String bar() {
        Snapshot now = sample();
        long[] points = curve;
        String text = String.format(Locale.ROOT, "%s %d%% · 已用 %d 秒", points != null ? "预计" : "进度",
                Math.round(fraction() * 100), now.elapsed / 1000);
        return points != null && now.elapsed > points[points.length - 2] ? text + " · 已超上次" : text;
    }

    static String describe() {
        if (state != State.PREPARING) return null;
        Snapshot now = sample();
        int current = Math.min(now.stage, STEPS.length - 1);
        StringBuilder text = new StringBuilder(String.format(Locale.ROOT, "GPU 准备中 · 已用 %d 秒\n%s %s%s",
                now.elapsed / 1000, current < 5 ? "第 " + (current + 1) + "/5 步" : "收尾",
                now.stage > 5 ? "完成" : STEPS[current], now.detail));
        long elapsed = now.elapsed;
        if (curve == null) text.append("\n按钮进度按已完成步骤和已读权重计，不是时间比例");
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

package app.alphafocus;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.zip.ZipInputStream;

final class Gpu {
    enum State { OFF, PREPARING, READY, SESSION, FAILED }

    private static final Handler main = new Handler(Looper.getMainLooper());
    private static final ExecutorService worker = Executors.newSingleThreadExecutor();
    private static WildlifeModel selected, loaded;
    private static volatile int generation;
    private static State state = State.OFF;
    private static long network;
    private static Runnable listener;

    private static native long load(String model, String prefix);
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
        if (selected == model && state != State.FAILED) return;
        selected = model;
        int ticket = ++generation;
        update(model == null ? State.OFF : State.PREPARING);
        Context app = context.getApplicationContext();
        worker.execute(() -> {
            if (ticket != generation) return;
            if (network == 0 || loaded != model) {
                discard();
                if (model == null) return;
                try {
                    System.loadLibrary("afgpu");
                    network = prepare(app, model);
                    loaded = model;
                } catch (Exception | LinkageError e) {
                    network = 0;
                }
            }
            State result = network == 0 ? State.FAILED : State.READY;
            main.post(() -> { if (ticket == generation) update(result); });
        });
    }

    private static void discard() {
        if (network != 0) release(network);
        network = 0;
        loaded = null;
    }

    private static long prepare(Context app, WildlifeModel model) throws Exception {
        String prefix = "opt/af/models/" + (model == WildlifeModel.YOLO11 ? "yolo11n" : model.id) + "_416.ncnn";
        File dir = app.getCacheDir();
        File param = new File(dir, prefix + ".param");
        File weights = new File(dir, prefix + ".bin");
        Files.deleteIfExists(param.toPath());
        Files.deleteIfExists(weights.toPath());
        try {
            try (ZipInputStream zip = new ZipInputStream(app.getAssets().open("ubuntu.zip"))) {
                int found = 0;
                for (Entry entry : Payload.RUNTIME) {
                    if (!entry.name.equals(zip.getNextEntry().getName())) throw new IOException();
                    if (entry.name.equals(prefix + ".param") || entry.name.equals(prefix + ".bin")) {
                        entry.extract(dir, zip);
                        if (++found == 2) break;
                    }
                }
                if (found != 2) throw new IOException();
            }
            return load(model.id, new File(dir, prefix).getPath());
        } finally {
            param.delete();
            weights.delete();
        }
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

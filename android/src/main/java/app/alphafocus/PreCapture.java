package app.alphafocus;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.net.Uri;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.provider.MediaStore;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.Consumer;

/**
 * 取景帧预拍：内存里一直保留最近 2 秒的取景 JPEG，触发后再收 1 秒，
 * 原样（不重新压缩）写到相册 DCIM/AlphaFocus/AF_时间/ 下。
 * 写入用 MediaStore，Android 10 以上写自己的图片不需要存储权限。
 */
final class PreCapture {
    static final long BEFORE_MS = 2000, AFTER_MS = 1000;
    private static final int MAX_FRAMES = 150;              // 30 fps × 3 秒 = 90，留余量
    private static final long MAX_BYTES = 64L << 20;        // 每帧约 100–300 KB
    private static final long MIN_FREE_BYTES = 200L << 20;
    // 写盘单线程，跨会话共用：会话结束后正在写的片段继续写完
    private static final ExecutorService WRITER = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "precapture");
        t.setPriority(Thread.MIN_PRIORITY);
        return t;
    });

    private final ContentResolver resolver;
    private final Consumer<String> report;                  // 在主线程回调结果文字
    private final Handler main = new Handler(Looper.getMainLooper());
    private final PreBuffer buffer;
    private final MotionTrigger motion = new MotionTrigger();
    private final boolean auto;

    PreCapture(ContentResolver resolver, boolean auto, Consumer<String> report) {
        this.resolver = resolver;
        this.auto = auto;
        this.report = report;
        buffer = new PreBuffer(BEFORE_MS, AFTER_MS, MAX_FRAMES, MAX_BYTES, clip -> WRITER.execute(() -> save(clip)));
    }

    /** 取景线程里每收到一帧调用一次。 */
    void add(Finder.Frame frame) {
        buffer.add(new PreBuffer.Shot(frame.time, frame.wall, frame.jpeg));
        if (auto && motion.update(frame.time, frame.target()) && buffer.trigger("动作"))
            post("检测到动作 · 正在保存前 2 秒 + 后 1 秒");
    }

    /** 手动触发（按钮 / 音量键）。返回是否开始了新的一段。 */
    boolean trigger(String why) {
        boolean started = buffer.trigger(why);
        post(started ? why + " · 正在保存前 2 秒 + 后 1 秒" : buffer.collecting() ? "上一段还在收集，稍等" : "还没有画面");
        return started;
    }

    /** 会话结束时调用：正在收集的片段按已有帧保存。 */
    void finish() { buffer.flush(); }

    private void post(String text) { main.post(() -> report.accept(text)); }

    private void save(PreBuffer.Clip clip) {
        if (clip.shots.isEmpty()) return;
        if (Environment.getExternalStorageDirectory().getUsableSpace() < MIN_FREE_BYTES) {
            post("手机剩余空间不足 200 MB · 预拍未保存");
            return;
        }
        String stamp = new SimpleDateFormat("yyyyMMdd_HHmmss_SSS", Locale.ROOT).format(new Date(clip.triggerWall));
        String folder = Environment.DIRECTORY_DCIM + "/AlphaFocus/AF_" + stamp + "/";
        Uri collection = MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY);
        int saved = 0;
        for (int i = 0; i < clip.shots.size(); i++) {
            PreBuffer.Shot shot = clip.shots.get(i);
            long offset = shot.time - clip.triggerTime;
            // 文件名按序号排序；触发帧带 _T，方便在相册里找到“按下那一刻”
            String name = String.format(Locale.ROOT, "AF_%s_%03d%s.jpg", stamp, i, i == clip.triggerIndex ? "_T" : "");
            ContentValues values = new ContentValues();
            values.put(MediaStore.Images.Media.DISPLAY_NAME, name);
            values.put(MediaStore.Images.Media.MIME_TYPE, "image/jpeg");
            values.put(MediaStore.Images.Media.RELATIVE_PATH, folder);
            values.put(MediaStore.Images.Media.DATE_TAKEN, clip.triggerWall + offset);
            values.put(MediaStore.Images.Media.DESCRIPTION,
                    String.format(Locale.ROOT, "AlphaFocus 取景预拍 · %s · %+d ms", clip.reason, offset));
            values.put(MediaStore.Images.Media.IS_PENDING, 1);
            Uri uri = null;
            try {
                uri = resolver.insert(collection, values);
                if (uri == null) continue;
                try (OutputStream out = resolver.openOutputStream(uri)) {
                    if (out == null) throw new java.io.IOException("无法打开输出");
                    out.write(shot.jpeg);
                }
                values.clear();
                values.put(MediaStore.Images.Media.IS_PENDING, 0);
                resolver.update(uri, values, null, null);
                saved++;
            } catch (Exception e) {
                if (uri != null) {
                    try { resolver.delete(uri, null, null); } catch (Exception ignored) {}
                }
            }
        }
        int total = clip.shots.size();
        post(String.format(Locale.ROOT, "预拍已保存 %d/%d 张%s · 相册 DCIM/AlphaFocus/AF_%s",
                saved, total, clip.partial ? "（会话结束，触发后不足 1 秒）" : "", stamp));
    }
}

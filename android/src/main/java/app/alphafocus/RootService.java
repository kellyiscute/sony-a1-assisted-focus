package app.alphafocus;

import android.content.Context;
import android.os.Binder;
import android.os.ParcelFileDescriptor;
import android.os.Process;
import android.system.Os;
import android.system.OsConstants;
import android.system.StructStat;

import java.io.*;
import java.nio.channels.FileLock;
import java.nio.file.*;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.zip.ZipInputStream;

public final class RootService extends IRoot.Stub {
    private static final File BASE = new File("/data/local/alphafocus");
    private static final File ROOT = new File(BASE, Payload.VERSION);
    private static final File STAGE = new File(BASE, "installing");
    private final Context context;
    private final int owner;
    private final AtomicBoolean inUse = new AtomicBoolean();

    public RootService(Context context) {
        this.context = context;
        owner = context.getApplicationInfo().uid;
    }

    private static native int enter(String dir, int control, int preview, String model, int gpu, String[] link);

    private void authorize() {
        if (Process.myUid() != 0 || Binder.getCallingUid() != owner)
            throw new SecurityException("仅限本应用和 root 模式的 Shizuku");
    }

    private static void privateDir(File dir) throws Exception {
        StructStat st = Os.lstat(dir.getPath());
        if (!OsConstants.S_ISDIR(st.st_mode) || st.st_uid != 0 || (st.st_mode & 077) != 0)
            throw new IOException("非本应用私有目录，拒绝使用");
    }

    private interface Operation { String apply() throws Exception; }

    private String exclusive(Operation op) {
        authorize();
        if (!inUse.compareAndSet(false, true)) return "请先停止已有会话";
        try {
            if (!Process.is64Bit() || !System.getProperty("os.arch", "").equals("aarch64"))
                return "需要 arm64 的 Shizuku 进程";
            System.loadLibrary("afbridge");
            if (!BASE.exists()) Os.mkdir(BASE.getPath(), 0700);
            privateDir(BASE);
            try (RandomAccessFile lock = new RandomAccessFile(new File(BASE, "lock"), "rw");
                 FileLock hold = lock.getChannel().tryLock()) {
                if (hold == null) return "已有会话，请先停止";
                return op.apply();
            }
        } catch (Exception | LinkageError e) {
            return "环境错误：" + e.getClass().getSimpleName() + " " + e.getMessage();
        } finally {
            inUse.set(false);
        }
    }

    @Override public String probe() {
        return exclusive(() -> (ROOT.isDirectory() ? "READY " : "NEW ") +
            "root · arm64 · " + Os.sysconf(OsConstants._SC_PAGESIZE) / 1024 + "K 页 · 可用 " +
            BASE.getUsableSpace() / 1048576 + " MB");
    }

    private static void clearStage(Path path) throws IOException {
        if (Files.isDirectory(path, LinkOption.NOFOLLOW_LINKS)) {
            try (DirectoryStream<Path> children = Files.newDirectoryStream(path)) {
                for (Path child : children) clearStage(child);
            }
        }
        Files.deleteIfExists(path);
    }

    @Override public String install(ParcelFileDescriptor[] sdk) {
        try {
            return exclusive(() -> {
                if (sdk == null || sdk.length != Payload.SDK.length) return "SDK 文件数量不匹配";
                if (ROOT.exists()) return "已安装此版本";
                if (BASE.getUsableSpace() < 160L * 1048576) return "至少需要 160 MB 可用空间";
                clearStage(STAGE.toPath());
                Os.mkdir(STAGE.getPath(), 0700);
                try {
                    File app = new File(STAGE, "opt/af");
                    for (int i = 0; i < sdk.length; ++i) {
                        try (InputStream in = new ParcelFileDescriptor.AutoCloseInputStream(sdk[i])) {
                            Payload.SDK[i].extract(app, in);
                        }
                    }
                    try (ZipInputStream zip = new ZipInputStream(context.getAssets().open("ubuntu.zip"))) {
                        for (Entry entry : Payload.RUNTIME) {
                            if (!entry.name.equals(zip.getNextEntry().getName()))
                                throw new IOException("Ubuntu 清单不匹配");
                            entry.extract(STAGE, zip);
                        }
                        if (zip.getNextEntry() != null) throw new IOException("未知运行文件");
                    }
                    for (String path : new String[]{"proc","sys","dev/bus/usb","dev/shm","tmp"})
                        Files.createDirectories(new File(STAGE, path).toPath());
                    for (String path : new String[]{"dev/null","dev/urandom"})
                        Files.createFile(new File(STAGE, path).toPath());
                    for (WildlifeModel model : WildlifeModel.values()) {
                        int code = enter(STAGE.getPath(), -1, -1, model.id, -1, null);
                        if (code != 0) return model.title + " · " + reason(code);
                    }
                    Os.rename(STAGE.getPath(), ROOT.getPath());
                    return "OK";
                } finally {
                    clearStage(STAGE.toPath());
                }
            });
        } finally {
            if (sdk != null) for (ParcelFileDescriptor p : sdk) close(p);
        }
    }

    static void close(ParcelFileDescriptor p) {
        try { if (p != null) p.close(); } catch (IOException ignored) {}
    }

    @Override public String run(ParcelFileDescriptor control, ParcelFileDescriptor preview, String model,
                                ParcelFileDescriptor gpu, String[] link) {
        try {
            return exclusive(() -> {
                if (WildlifeModel.find(model) == null) return "未知模型，请重新选择";
                if (link == null || link.length > 5) return "连接设置无效";
                privateDir(ROOT);
                for (Entry entry : Payload.RUNTIME) entry.check(ROOT);
                for (Entry entry : Payload.SDK) entry.check(new File(ROOT, "opt/af"));
                int code = enter(ROOT.getPath(), control.getFd(), preview.getFd(), model,
                        gpu == null ? -1 : gpu.getFd(), link);
                return code == 0 ? "已停止并断开" : reason(code);
            });
        } finally {
            close(control);
            close(preview);
            close(gpu);
        }
    }

    private static String reason(int code) {
        String step;
        switch (code) {
            case 1: case 20: step = "模型、JPEG 或 USB 适配器自检失败"; break;
            case 2: step = "取景中断，请检查 USB 和机身实时取景后重新连接"; break;
            case 21: step = "SDK 未连上 USB ILCE-1：检查 PC 遥控、线材及占用"; break;
            case 22: step = "GPU 超时或推理失败，已断开 · 可改用 CPU"; break;
            case 23: step = "Wi-Fi 中没找到 ILCE-1：确认相机已连上同一网络并开启 PC 遥控，或填写相机 IP"; break;
            case 24: step = "相机 SSH 指纹与上次不同，已拒绝连接 · 确认是自己的相机后可清除记住的指纹"; break;
            case 25: step = "相机开启了访问认证，请填写机身上显示的用户名和密码"; break;
            case 26: step = "访问认证失败：用户名或密码不对"; break;
            case 27: step = "Wi-Fi 连接失败：检查相机 PC 遥控设置，首次连接请在机身上确认配对"; break;
            case 32: step = "无法创建私有挂载命名空间"; break;
            case 34: case 35: case 36: step = "无法挂载 proc、sys 或设备节点"; break;
            case 37: step = "无法挂载 /dev/bus/usb，请检查 OTG 和访问权限"; break;
            case 38: step = "无法进入 chroot"; break;
            case 39: step = "无法限制运行进程权限"; break;
            case 40: case 41: case 127: step = "检查执行权限、SELinux、加载器、库和页大小"; break;
            case 43: step = "进程超时已终止，请检查机身"; break;
            default: step = "运行异常，检查 Shizuku 权限和系统日志";
        }
        return step + " (" + code + ")";
    }

    @Override public void destroy() {
        if (Binder.getCallingUid() == 0 || Binder.getCallingUid() == owner) System.exit(0);
    }
}

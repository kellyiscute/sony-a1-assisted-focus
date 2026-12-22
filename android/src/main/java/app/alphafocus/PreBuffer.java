package app.alphafocus;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;

/**
 * 预拍环形缓冲（纯 Java，无 Android 依赖，可在电脑上单独测试）。
 *
 * 一直保留最近 beforeMs 的取景帧（原始 JPEG 字节，不保留 Bitmap）。触发后继续收 afterMs，
 * 然后把 [触发 - beforeMs, 触发 + afterMs] 内的帧交给 Sink。时间用帧头里的单调时钟毫秒。
 * 同一时间只收一段；收集中再次触发会被忽略。
 */
final class PreBuffer {
    static final class Shot {
        final long time;     // 帧头时间（与 SystemClock.uptimeMillis 同源的单调毫秒）
        final long wall;     // 收到时的墙钟毫秒，用于相册时间
        final byte[] jpeg;

        Shot(long time, long wall, byte[] jpeg) {
            this.time = time;
            this.wall = wall;
            this.jpeg = jpeg;
        }
    }

    static final class Clip {
        final String reason;
        final long triggerTime, triggerWall;
        final List<Shot> shots;
        final int triggerIndex;   // shots 里对应触发时刻的那一帧
        final boolean partial;    // 会话结束时触发后的部分没收满

        Clip(String reason, long triggerTime, long triggerWall, List<Shot> shots, int triggerIndex, boolean partial) {
            this.reason = reason;
            this.triggerTime = triggerTime;
            this.triggerWall = triggerWall;
            this.shots = shots;
            this.triggerIndex = triggerIndex;
            this.partial = partial;
        }
    }

    interface Sink { void clip(Clip clip); }

    private final long beforeMs, afterMs, maxBytes;
    private final int maxFrames;
    private final Sink sink;
    private final ArrayDeque<Shot> frames = new ArrayDeque<>();
    private long bytes;
    private boolean collecting;
    private long triggerTime, triggerWall;
    private String reason;

    PreBuffer(long beforeMs, long afterMs, int maxFrames, long maxBytes, Sink sink) {
        this.beforeMs = beforeMs;
        this.afterMs = afterMs;
        this.maxFrames = maxFrames;
        this.maxBytes = maxBytes;
        this.sink = sink;
    }

    /** 新的一帧（按时间递增调用）。可能在本线程里回调 Sink。 */
    void add(Shot shot) {
        Clip done = null;
        synchronized (this) {
            if (!frames.isEmpty() && shot.time < frames.peekLast().time) return;  // 时间倒退：丢弃
            frames.addLast(shot);
            bytes += shot.jpeg.length;
            long keepFrom = (collecting ? triggerTime : shot.time) - beforeMs;
            while (!frames.isEmpty() && frames.peekFirst().time < keepFrom) dropFirst();
            boolean full = frames.size() > maxFrames || bytes > maxBytes;
            if (collecting && (shot.time >= triggerTime + afterMs || full)) done = finish(full);
            else while (frames.size() > maxFrames || bytes > maxBytes) dropFirst();
        }
        if (done != null) sink.clip(done);
    }

    /** 以缓冲里最新一帧为触发时刻开始一段预拍。缓冲为空或正在收集时返回 false。 */
    synchronized boolean trigger(String why) {
        if (collecting || frames.isEmpty()) return false;
        Shot last = frames.peekLast();
        collecting = true;
        triggerTime = last.time;
        triggerWall = last.wall;
        reason = why;
        return true;
    }

    synchronized boolean collecting() { return collecting; }

    /** 会话结束：正在收集的片段按已有帧交出，清空缓冲。 */
    void flush() {
        Clip done = null;
        synchronized (this) {
            if (collecting) done = finish(true);
            frames.clear();
            bytes = 0;
        }
        if (done != null) sink.clip(done);
    }

    private Clip finish(boolean partial) {
        List<Shot> shots = new ArrayList<>();
        int index = -1;
        for (Shot s : frames) {
            if (s.time < triggerTime - beforeMs || s.time > triggerTime + afterMs) continue;
            if (index < 0 && s.time >= triggerTime) index = shots.size();
            shots.add(s);
        }
        collecting = false;
        // 交出后只保留最新一帧之前 beforeMs 的部分，供下一次触发
        long newest = frames.isEmpty() ? 0 : frames.peekLast().time;
        while (!frames.isEmpty() && frames.peekFirst().time < newest - beforeMs) dropFirst();
        while (frames.size() > maxFrames || bytes > maxBytes) dropFirst();
        return new Clip(reason, triggerTime, triggerWall, shots, Math.max(index, 0), partial);
    }

    private void dropFirst() {
        bytes -= frames.removeFirst().jpeg.length;
    }
}

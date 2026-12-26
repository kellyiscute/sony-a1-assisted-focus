package app.alphafocus;

import java.util.ArrayDeque;

/**
 * 根据跟踪目标框判断“动物突然动作”（纯 Java，可在电脑上单独测试）。
 *
 * 只看助手正在跟随的那个框（帧头里的目标框，只在「开始辅助」后才有）：
 * 在 windowMs 内，框中心移动超过框对角线的 moveFraction，或面积变化超过 areaRatio 倍，就触发。
 * 稳定跟住 stableMs 之后才允许触发；相邻两帧框几乎不重叠时视为换了目标，重新计时；
 * 两次触发至少间隔 cooldownMs。阈值都需要实拍再调。
 */
final class MotionTrigger {
    long windowMs = 300, stableMs = 600, cooldownMs = 4000;
    float moveFraction = 0.5f, areaRatio = 1.6f, switchIou = 0.1f;

    private static final class Sample {
        final long t;
        final float x0, y0, x1, y1;

        Sample(long t, float[] b) {
            this.t = t;
            x0 = b[0]; y0 = b[1]; x1 = b[2]; y1 = b[3];
        }
        float cx() { return (x0 + x1) / 2; }
        float cy() { return (y0 + y1) / 2; }
        float area() { return Math.max(1e-6f, (x1 - x0) * (y1 - y0)); }
        float diagonal() { return (float) Math.hypot(x1 - x0, y1 - y0); }
    }

    private final ArrayDeque<Sample> history = new ArrayDeque<>();
    private long since = -1, lastFire = Long.MIN_VALUE / 2;

    /**
     * @param box 归一化 {x0, y0, x1, y1}；没有目标时传 null
     * @return 这一帧是否触发预拍
     */
    boolean update(long t, float[] box) {
        if (box == null || box[2] <= box[0] || box[3] <= box[1]) { reset(); return false; }
        Sample s = new Sample(t, box);
        Sample prev = history.peekLast();
        if (prev != null && (t <= prev.t || iou(prev, s) < switchIou)) reset();
        if (history.isEmpty()) since = t;
        history.addLast(s);
        while (history.size() > 1 && history.peekFirst().t < t - windowMs) history.removeFirst();
        if (t - since < stableMs || t - lastFire < cooldownMs) return false;

        Sample ref = history.peekFirst();
        float moved = (float) Math.hypot(s.cx() - ref.cx(), s.cy() - ref.cy()) / Math.max(ref.diagonal(), 0.02f);
        float grow = s.area() / ref.area();
        if (moved >= moveFraction || grow >= areaRatio || grow <= 1 / areaRatio) {
            lastFire = t;
            return true;
        }
        return false;
    }

    void reset() {
        history.clear();
        since = -1;
    }

    private static float iou(Sample a, Sample b) {
        float ix = Math.max(0, Math.min(a.x1, b.x1) - Math.max(a.x0, b.x0));
        float iy = Math.max(0, Math.min(a.y1, b.y1) - Math.max(a.y0, b.y0));
        float inter = ix * iy, union = a.area() + b.area() - inter;
        return union > 0 ? inter / union : 0;
    }
}

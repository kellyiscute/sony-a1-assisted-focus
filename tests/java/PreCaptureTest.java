package app.alphafocus;

import java.util.ArrayList;
import java.util.List;

/**
 * PreBuffer / MotionTrigger 的离线测试（不需要 Android）：
 *   bash tests/java/run.sh
 */
public final class PreCaptureTest {
    private static int failures;

    private static void check(boolean ok, String what) {
        if (!ok) { System.out.println("  FAIL: " + what); failures++; }
    }

    private static PreBuffer.Shot shot(long t) { return new PreBuffer.Shot(t, 1_000_000 + t, new byte[1000]); }

    public static void main(String[] args) {
        System.out.println("1. 前 2 秒 + 后 1 秒，30 fps");
        {
            List<PreBuffer.Clip> clips = new ArrayList<>();
            PreBuffer b = new PreBuffer(2000, 1000, 150, 48L << 20, clips::add);
            for (int i = 0; i <= 300; i++) {           // 10 秒
                b.add(shot(i * 33L));
                if (i == 200) check(b.trigger("按钮"), "应能触发");
            }
            check(clips.size() == 1, "应交出 1 段，实际 " + clips.size());
            PreBuffer.Clip c = clips.get(0);
            long first = c.shots.get(0).time, last = c.shots.get(c.shots.size() - 1).time;
            check(c.triggerTime == 200 * 33L, "触发时刻是触发时最新一帧");
            check(first >= c.triggerTime - 2000 && first < c.triggerTime - 1950, "最早一帧约在触发前 2 秒：" + (first - c.triggerTime));
            check(last <= c.triggerTime + 1000 && last > c.triggerTime + 950, "最晚一帧约在触发后 1 秒：" + (last - c.triggerTime));
            check(c.shots.get(c.triggerIndex).time == c.triggerTime, "triggerIndex 指向触发帧");
            check(c.shots.size() >= 88 && c.shots.size() <= 92, "约 90 帧，实际 " + c.shots.size());
            check(!c.partial, "完整片段");
            check(!b.collecting(), "交出后不再收集");
        }
        System.out.println("2. 收集中再次触发被忽略；交出后可以再触发");
        {
            List<PreBuffer.Clip> clips = new ArrayList<>();
            PreBuffer b = new PreBuffer(2000, 1000, 150, 48L << 20, clips::add);
            for (int i = 0; i < 100; i++) b.add(shot(i * 33L));
            check(b.trigger("a"), "第一次触发");
            b.add(shot(100 * 33L));
            check(!b.trigger("b"), "收集中应忽略");
            for (int i = 101; i < 200; i++) b.add(shot(i * 33L));
            check(clips.size() == 1, "第一段已交出");
            check(b.trigger("c"), "交出后可再次触发");
            check(clips.get(0).reason.equals("a"), "原因保持为第一次的");
        }
        System.out.println("3. 会话结束时，收集中的片段按已有帧交出");
        {
            List<PreBuffer.Clip> clips = new ArrayList<>();
            PreBuffer b = new PreBuffer(2000, 1000, 150, 48L << 20, clips::add);
            for (int i = 0; i < 90; i++) b.add(shot(i * 33L));
            b.trigger("x");
            for (int i = 90; i < 100; i++) b.add(shot(i * 33L));
            b.flush();
            check(clips.size() == 1 && clips.get(0).partial, "应交出 1 段 partial");
            check(!b.trigger("y"), "flush 后缓冲为空，不能触发");
        }
        System.out.println("4. 空缓冲不能触发；内存上限生效");
        {
            List<PreBuffer.Clip> clips = new ArrayList<>();
            PreBuffer b = new PreBuffer(2000, 1000, 150, 20_000, clips::add);   // 只够 20 帧
            check(!b.trigger("x"), "空缓冲不能触发");
            for (int i = 0; i < 100; i++) b.add(shot(i * 33L));
            b.trigger("x");
            for (int i = 100; i < 140; i++) b.add(shot(i * 33L));
            check(clips.size() == 1 && clips.get(0).shots.size() <= 21, "超出内存上限时提前交出");
        }

        System.out.println("5. 静止或轻微抖动的动物：不触发");
        {
            MotionTrigger m = new MotionTrigger();
            boolean fired = false;
            for (int i = 0; i < 300; i++) {
                float j = (i % 2) * 0.004f;
                fired |= m.update(i * 33L, new float[]{0.4f + j, 0.4f, 0.6f + j, 0.6f});
            }
            check(!fired, "不应触发");
        }
        System.out.println("6. 稳定跟住后突然起跑：触发一次，冷却期内不重复");
        {
            MotionTrigger m = new MotionTrigger();
            int fires = 0;
            float x = 0.3f;
            for (int i = 0; i < 200; i++) {
                if (i >= 60) x += 0.03f;                 // 每帧移动 0.03，框宽 0.2
                if (x > 0.7f) x = 0.3f;                  // 跑出去后回到左边重来（跳变会被当作换目标）
                if (m.update(i * 33L, new float[]{x, 0.4f, x + 0.2f, 0.6f})) fires++;
            }
            check(fires >= 1, "应触发");
            check(fires <= 2, "6.6 秒内（冷却 4 秒）最多 2 次，实际 " + fires);
        }
        System.out.println("7. 鸟展翅：框面积迅速变大，触发");
        {
            MotionTrigger m = new MotionTrigger();
            boolean fired = false;
            float w = 0.1f;
            for (int i = 0; i < 60; i++) {
                if (i >= 30) w = Math.min(0.3f, w * 1.12f);
                fired |= m.update(i * 33L, new float[]{0.5f - w / 2, 0.5f - w / 2, 0.5f + w / 2, 0.5f + w / 2});
            }
            check(fired, "应触发");
        }
        System.out.println("8. 换目标（框跳到别处）：不触发");
        {
            MotionTrigger m = new MotionTrigger();
            boolean fired = false;
            for (int i = 0; i < 100; i++) {
                float x = i < 50 ? 0.1f : 0.7f;
                fired |= m.update(i * 33L, new float[]{x, 0.4f, x + 0.15f, 0.6f});
            }
            check(!fired, "跳变应视为换目标，不触发");
        }
        System.out.println("9. 刚开始跟住（不足 0.6 秒）就在动：不触发");
        {
            MotionTrigger m = new MotionTrigger();
            boolean fired = false;
            float x = 0.1f;
            for (int i = 0; i < 15; i++) { x += 0.03f; fired |= m.update(i * 33L, new float[]{x, 0.4f, x + 0.2f, 0.6f}); }
            check(!fired, "稳定时间不足，不触发");
        }
        System.out.println("10. 目标丢失后重置");
        {
            MotionTrigger m = new MotionTrigger();
            boolean fired = false;
            for (int i = 0; i < 30; i++) fired |= m.update(i * 33L, new float[]{0.4f, 0.4f, 0.6f, 0.6f});
            m.update(30 * 33L, null);
            float x = 0.4f;
            for (int i = 31; i < 45; i++) { x += 0.03f; fired |= m.update(i * 33L, new float[]{x, 0.4f, x + 0.2f, 0.6f}); }
            check(!fired, "丢失后重新计稳定时间");
        }
        System.out.println(failures == 0 ? "全部通过" : "共 " + failures + " 项失败");
        System.exit(failures == 0 ? 0 : 1);
    }
}

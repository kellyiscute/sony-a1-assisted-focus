package app.alphafocus;

import android.content.Context;
import android.graphics.*;
import android.view.View;
import java.io.*;
import java.util.Locale;

final class Finder extends View {
    static final class Frame {
        private final int[] fields = new int[18];
        final long time;
        final long wall;         // 收到这一帧时的墙钟毫秒（预拍文件的拍摄时间）
        final byte[] jpeg;       // 原始取景 JPEG，预拍直接存这份，不重新压缩
        final Bitmap image;

        Frame(DataInputStream in) throws IOException {
            for (int i = 0; i < fields.length; ++i) fields[i] = in.readInt();
            time = ((long)fields[2] << 32) | (fields[3] & 0xffffffffL);
            int n = fields[4];
            if (fields[0] != 0x41463131 || n < 4 || n > 16 * 1024 * 1024)
                throw new IOException("预览帧格式错误");
            byte[] data = new byte[n];
            in.readFully(data);
            wall = System.currentTimeMillis();
            jpeg = data;
            BitmapFactory.Options options = new BitmapFactory.Options();
            options.inJustDecodeBounds = true;
            BitmapFactory.decodeByteArray(data, 0, n, options);
            if (options.outWidth < 1 || options.outHeight < 1 ||
                    options.outWidth > 8192 || options.outHeight > 8192) throw new IOException("JPEG 尺寸错误");
            options.inJustDecodeBounds = false;
            options.inSampleSize = 1;
            while (Math.max(options.outWidth, options.outHeight) / options.inSampleSize > 1920)
                options.inSampleSize *= 2;
            image = BitmapFactory.decodeByteArray(data, 0, n, options);
            if (image == null) throw new IOException("JPEG 无法解码");
        }

        /** 助手正在跟随的目标框（归一化 x0,y0,x1,y1）；未开启辅助或没有目标时为 null。 */
        float[] target() {
            int[] f = fields;
            if (f[9] != 1) return null;
            return new float[]{f[12] / 10000f, f[13] / 10000f, f[14] / 10000f, f[15] / 10000f};
        }

        String stats(boolean active) {
            int[] h = fields;
            String timing = active ? String.format(Locale.ROOT, "  解码 %.1f  推理 %.1f  AF %s",
                    h[6]/1000f, h[7]/1000f, h[8] == 0 ? "—" : String.format(Locale.ROOT, "%.1f", h[8]/1000f)) : "";
            return String.format(Locale.ROOT, "#%d  %.1f fps  丢预览 %d  ·  取帧 %.1f%s ms",
                    h[1], h[16]/10f, h[17], h[5]/1000f, timing);
        }
    }

    private Frame frame;
    private boolean overlay;
    private final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final RectF rect = new RectF();

    Finder(Context context) {
        super(context);
        setBackgroundColor(Color.BLACK);
        pen.setColor(0xffffbe51);
        pen.setStyle(Paint.Style.STROKE);
        pen.setStrokeWidth(2 * getResources().getDisplayMetrics().density);
    }

    void display(Frame value, boolean active) {
        frame = value;
        overlay = active;
        invalidate();
    }

    @Override protected void onDraw(Canvas canvas) {
        if (frame == null) return;
        Bitmap image = frame.image;
        float scale = Math.min((float)getWidth()/image.getWidth(), (float)getHeight()/image.getHeight());
        float w = scale * image.getWidth(), h = scale * image.getHeight();
        float left = (getWidth() - w)/2, top = (getHeight() - h)/2;
        rect.set(left, top, left + w, top + h);
        canvas.drawBitmap(image, null, rect, pen);
        int[] f = frame.fields;
        if (!overlay || f[9] != 1) return;
        float x = left + w * f[10]/10000, y = top + h * f[11]/10000;
        float r = pen.getStrokeWidth() * 5;
        canvas.drawRect(left + w*f[12]/10000, top + h*f[13]/10000,
                left + w*f[14]/10000, top + h*f[15]/10000, pen);
        canvas.drawLine(x-r, y, x+r, y, pen);
        canvas.drawLine(x, y-r, x, y+r, pen);
    }
}

package app.alphafocus;

import android.content.Context;
import android.content.SharedPreferences;
import java.net.Inet4Address;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

final class CameraLink {
    final boolean network;
    final String ip, user, password, fingerprint;

    private CameraLink(boolean network, String ip, String user, String password, String fingerprint) {
        this.network = network;
        this.ip = ip;
        this.user = user;
        this.password = password;
        this.fingerprint = fingerprint;
    }

    static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences("link", Context.MODE_PRIVATE);
    }

    static CameraLink load(Context context) {
        SharedPreferences p = prefs(context);
        return new CameraLink(p.getBoolean("network", false), p.getString("ip", ""), p.getString("user", ""),
                p.getString("password", ""), p.getString("fingerprint", ""));
    }

    static boolean validIp(String text) {
        if (text.isEmpty()) return true;
        String[] parts = text.split("\\.", -1);
        if (parts.length != 4) return false;
        for (String part : parts) {
            if (part.isEmpty() || part.length() > 3 || !part.chars().allMatch(Character::isDigit)) return false;
            if (Integer.parseInt(part) > 255) return false;
        }
        return true;
    }

    String problem() {
        if (!network) return null;
        if (!validIp(ip)) return "相机 IP 格式不对，例如 192.168.43.120，留空则自动搜索";
        if (user.isEmpty() != password.isEmpty()) return "访问认证需要同时填用户名和密码，未开认证则都留空";
        for (String value : new String[]{user, password})
            if (value.length() > 256 || value.chars().anyMatch(c -> c < 0x20)) return "用户名或密码含有不支持的字符";
        return null;
    }

    String[] environment() {
        if (!network) return new String[0];
        List<String> env = new ArrayList<>();
        env.add("AF_LINK=ip");
        if (!ip.isEmpty()) env.add("AF_IP=" + ip);
        if (!user.isEmpty()) {
            env.add("AF_USER=" + user);
            env.add("AF_PASSWORD=" + password);
        }
        if (!fingerprint.isEmpty()) env.add("AF_FINGERPRINT=" + fingerprint);
        return env.toArray(new String[0]);
    }

    static boolean validFingerprint(String hex) {
        return !hex.isEmpty() && hex.length() <= 2048 && hex.length() % 2 == 0 &&
                hex.chars().allMatch(c -> (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
    }

    static String shortPrint(String hex) {
        StringBuilder text = new StringBuilder();
        for (int i = 0; i + 1 < hex.length(); i += 2) {
            char c = (char) Integer.parseInt(hex.substring(i, i + 2), 16);
            text.append(c >= 0x21 && c < 0x7f ? c : '?');
        }
        String printable = text.toString();
        boolean readable = printable.indexOf('?') < 0;
        String shown = readable ? printable : hex.toUpperCase(Locale.ROOT);
        return shown.length() <= 24 ? shown : shown.substring(0, 12) + "…" + shown.substring(shown.length() - 8);
    }
}

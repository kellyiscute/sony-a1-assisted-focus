package app.alphafocus;

import java.io.*;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.StandardOpenOption;
import java.security.MessageDigest;

final class Entry {
    final String name;
    final int size;
    private final String digest;

    Entry(String name, int size, String digest) {
        this.name = name;
        this.size = size;
        this.digest = digest;
    }

    void extract(File dir, InputStream input) throws Exception {
        File file = new File(dir, name);
        Files.createDirectories(file.getParentFile().toPath());
        try (OutputStream out = Files.newOutputStream(file.toPath(), StandardOpenOption.CREATE_NEW)) {
            verify(input, out);
        }
        if ((name.endsWith("/af_assist") || name.startsWith("lib/ld-")) && !file.setExecutable(true, true))
            throw new IOException("无法设置执行权限");
    }

    void check(File dir) throws Exception {
        try (InputStream input = Files.newInputStream(new File(dir, name).toPath(), LinkOption.NOFOLLOW_LINKS)) {
            verify(input, null);
        }
    }

    private void verify(InputStream input, OutputStream out) throws Exception {
        MessageDigest hash = MessageDigest.getInstance("SHA-256");
        byte[] buf = new byte[65536];
        for (int left = size; left > 0;) {
            int n = input.read(buf, 0, Math.min(left, buf.length));
            if (n <= 0) throw new IOException("不完整：" + name);
            hash.update(buf, 0, n);
            if (out != null) out.write(buf, 0, n);
            left -= n;
        }
        StringBuilder hex = new StringBuilder();
        for (byte b : hash.digest()) hex.append(Integer.toHexString(256 + (b & 255)).substring(1));
        if (input.read() != -1 || !digest.contentEquals(hex))
            throw new IOException("版本或校验不匹配：" + name);
    }
}

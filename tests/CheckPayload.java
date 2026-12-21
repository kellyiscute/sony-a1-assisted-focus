package app.alphafocus;

import java.io.*;
import java.nio.file.*;
import java.util.zip.*;

public final class CheckPayload {
    public static void main(String[] args) throws Exception {
        File root = new File(args[1]);
        try (ZipFile apk = new ZipFile(args[0]);
             ZipInputStream zip = new ZipInputStream(apk.getInputStream(apk.getEntry("assets/ubuntu.zip")))) {
            for (Entry e : Payload.RUNTIME) {
                if (!zip.getNextEntry().getName().equals(e.name)) throw new IOException("Unexpected file");
                e.extract(root, zip);
                e.check(root);
            }
            if (zip.getNextEntry() != null) throw new IOException("Unexpected extra file");
            for (Entry e : Payload.SDK) {
                e.check(new File(args[2]));
                if (new File(root, "opt/af/" + e.name).exists() ||
                        apk.stream().anyMatch(z -> z.getName().endsWith("/" + e.name)))
                    throw new IOException("Private file in APK");
            }
        }
        Entry sample = Payload.RUNTIME[0];
        byte[] data = Files.readAllBytes(new File(root, sample.name).toPath());
        data[0] ^= 1;
        for (int size : new int[]{data.length, data.length - 1}) {
            Path dir = Files.createTempDirectory(root.toPath(), "invalid-");
            try {
                sample.extract(dir.toFile(), new ByteArrayInputStream(data, 0, size));
                throw new AssertionError("Tampered file accepted");
            } catch (IOException expected) {
                if (!expected.getMessage().contains(sample.name)) throw expected;
            }
        }
        System.out.println("Checked runtime and SDK pins; bad hashes and truncated files rejected");
    }
}

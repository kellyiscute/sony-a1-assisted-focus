package app.alphafocus;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import java.io.IOException;
import java.util.HashMap;
import java.util.Map;

final class SdkFolder {
    private static Map<String, Uri> files(ContentResolver resolver, Uri tree, String id) throws IOException {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
        Map<String, Uri> result = new HashMap<>();
        try (Cursor c = resolver.query(children, new String[]{Document.COLUMN_DISPLAY_NAME,
                Document.COLUMN_DOCUMENT_ID}, null, null, null)) {
            if (c == null) throw new IOException("无法读取目录");
            while (c.moveToNext())
                result.put(c.getString(0), DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(1)));
        }
        return result;
    }

    static String install(ContentResolver resolver, Uri tree, IRoot service) throws Exception {
        Map<String, Uri> root = files(resolver, tree, DocumentsContract.getTreeDocumentId(tree));
        if (!root.containsKey("CrAdapter")) throw new IOException("请选择包含 CrAdapter 的 linux_arm_v8 目录");
        files(resolver, tree, DocumentsContract.getDocumentId(root.get("CrAdapter")))
                .forEach((name, uri) -> root.put("CrAdapter/" + name, uri));
        ParcelFileDescriptor[] sdk = new ParcelFileDescriptor[Payload.SDK.length];
        try {
            for (int i = 0; i < sdk.length; i++) {
                String path = Payload.SDK[i].name;
                Uri uri = root.get(path);
                if (uri == null || (sdk[i] = resolver.openFileDescriptor(uri, "r")) == null)
                    throw new IOException("缺少 " + path);
            }
            return service.install(sdk);
        } finally {
            for (ParcelFileDescriptor fd : sdk) RootService.close(fd);
        }
    }
}

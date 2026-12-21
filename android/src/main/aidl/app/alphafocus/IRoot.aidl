package app.alphafocus;

import android.os.ParcelFileDescriptor;

interface IRoot {
    String probe() = 1;
    String install(in ParcelFileDescriptor[] sdk) = 2;
    String run(in ParcelFileDescriptor control, in ParcelFileDescriptor preview) = 3;
    void destroy() = 16777114;
}

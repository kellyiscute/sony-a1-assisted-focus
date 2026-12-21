package app.alphafocus;

import android.os.ParcelFileDescriptor;

interface IRoot {
    String probe() = 1;
    String install(in ParcelFileDescriptor[] sdk) = 2;
    String run(in ParcelFileDescriptor control, in ParcelFileDescriptor preview,
               String model, in @nullable ParcelFileDescriptor gpu) = 5;
    void destroy() = 16777114;
}

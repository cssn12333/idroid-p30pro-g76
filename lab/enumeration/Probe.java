package dev.local.p30vkcheck;
import android.app.Instrumentation;
import android.os.Bundle;
import java.io.File;
public final class Probe extends Instrumentation {
    private static native int query(String path, String out);
    private boolean stock;
    @Override public void onCreate(Bundle args) {
       super.onCreate(args);
       stock = "stock".equals(args.getString("driver"));
       start();
    }
    @Override public void onStart() {
        Bundle result = new Bundle();
        int status = 1;
        try {
            System.loadLibrary("vkquery");
            String path = stock ? "libvulkan.so" : getTargetContext().getApplicationInfo().nativeLibraryDir + "/libvulkan_panfrost.so";
            File out = new File(getTargetContext().getFilesDir(), stock ? "stock.txt" : "panvk.txt");
            status = query(path, out.getAbsolutePath());
            result.putString("result", "query exit " + status);
        } catch (Throwable t) { result.putString("error", t.toString()); }
        finish(status, result);
    }
}

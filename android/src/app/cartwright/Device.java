package app.cartwright;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;

import androidx.core.content.FileProvider;

import java.io.File;

/** What only Android can do. Called from src/platform.cpp. */
public final class Device {
    private Device() {}

    public static boolean hasStorage(Context c) {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return c.checkSelfPermission(android.Manifest.permission.WRITE_EXTERNAL_STORAGE) == android.content.pm.PackageManager.PERMISSION_GRANTED;
    }

    public static void askForStorage(Context c) {
        if (Build.VERSION.SDK_INT < 30) {
            if (c instanceof Activity)
                ((Activity) c).requestPermissions(new String[] {android.Manifest.permission.READ_EXTERNAL_STORAGE, android.Manifest.permission.WRITE_EXTERNAL_STORAGE}, 1);
            return;
        }
        try {
            start(c, new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + c.getPackageName())));
        } catch (ActivityNotFoundException e) {
            start(c, new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        }
    }

    // Emulators that open a file given to them, by console. Tried in order.
    private static String[] known(String system) {
        switch (system) {
            case "snes": return new String[] {"com.explusalpha.Snes9xPlus", "com.swordfish.lemuroid"};
            case "n64": return new String[] {"org.mupen64plusae.v3.fzurita.pro", "org.mupen64plusae.v3.fzurita", "com.swordfish.lemuroid"};
            case "nes": return new String[] {"com.explusalpha.NesEmu", "com.swordfish.lemuroid"};
            case "gb": return new String[] {"com.explusalpha.GbcEmu", "com.swordfish.lemuroid"};
            case "gba": return new String[] {"com.explusalpha.GbaEmu", "com.swordfish.lemuroid"};
            case "genesis": return new String[] {"com.explusalpha.MdEmu", "com.swordfish.lemuroid"};
            default: return new String[] {};
        }
    }

    private static String core(String system) {
        switch (system) {
            case "snes": return "snes9x";
            case "n64": return "mupen64plus_next_gles3";
            case "nes": return "fceumm";
            case "gb": return "gambatte";
            case "gba": return "mgba";
            case "genesis": return "genesis_plus_gx";
            default: return null;
        }
    }

    /** Returns null when an emulator was started, or what went wrong. */
    public static String play(Context c, String path, String system) {
        Uri uri;
        try {
            uri = FileProvider.getUriForFile(c, c.getPackageName() + ".files", new File(path));
        } catch (IllegalArgumentException e) {
            return "Android can't share a game from that folder.";
        }
        for (String name : known(system)) {
            if (c.getPackageManager().getLaunchIntentForPackage(name) == null) continue;
            if (view(c, uri, name)) return null;
        }
        // RetroArch takes a plain path and has to be told which core to use.
        for (String name : new String[] {"com.retroarch.aarch64", "com.retroarch"}) {
            if (core(system) == null || c.getPackageManager().getLaunchIntentForPackage(name) == null) continue;
            Intent i = new Intent(Intent.ACTION_MAIN);
            i.setClassName(name, "com.retroarch.browser.retroactivity.RetroActivityFuture");
            i.putExtra("ROM", path);
            i.putExtra("LIBRETRO", "/data/data/" + name + "/cores/" + core(system) + "_libretro_android.so");
            i.putExtra("CONFIGFILE", Environment.getExternalStorageDirectory() + "/Android/data/" + name + "/files/retroarch.cfg");
            i.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TASK);
            try {
                start(c, i);
                return null;
            } catch (ActivityNotFoundException | SecurityException e) {
                // Fall through to whatever else can open the file.
            }
        }
        return view(c, uri, null) ? null : "No emulator found. Install one such as Snes9x EX+ or RetroArch, then press Play again.";
    }

    private static boolean view(Context c, Uri uri, String name) {
        Intent i = new Intent(Intent.ACTION_VIEW);
        i.setDataAndType(uri, "application/octet-stream");
        i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        i.setPackage(name);
        try {
            start(c, i);
            return true;
        } catch (ActivityNotFoundException | SecurityException e) {
            return false;
        }
    }

    private static void start(Context c, Intent i) {
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        c.startActivity(i);
    }
}

// Duotone crash reports on Android (Duotone docs/CRASH_REPORTS.md "Android").
//
// Three jobs, all called from elsewhere:
// - recordExits (DuotoneActivity.onCreate, before Qt starts the native side): Android's own record of
//   how earlier runs ended (ApplicationExitInfo, Android 11+) written into each dead run's folder
//   (<data>/crash/run-<pid>-<start ms>/exit-info.txt, plus its trace), where DeadRuns.cpp's Classify
//   reads it at this start.
// - deviceInfo (DeviceInfo.cpp, JNI): what the C++ side can't read itself ("key: value" lines; the
//   C++ side keeps only the keys on its list).
// - share (ReportSender.cpp, JNI): the share sheet for a .duoreport, the fallback when it can't be
//   sent, through our own FileProvider (${applicationId}.reports, res/xml/duotone_reports.xml: the
//   reports folder, <data>/build/debug, only: ReportFiles::ReportsDir).
// And the foreground switch: DuotoneActivity's onPause / onResume tell CrashGuard (nativeForeground)
// so a run that dies in the background (a system kill) isn't taken for a crash. The state is also
// kept here (isBackground): an onPause before the app's library is loaded can't reach the native
// side, so CrashGuard::Begin asks.
package com.duotone.melonds;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Build;
import android.os.PowerManager;

import androidx.core.content.FileProvider;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.TimeZone;

public final class DuotoneReports
{
    // CrashGuard.cpp (Java_com_duotone_melonds_DuotoneReports_nativeForeground). Before Qt has loaded
    // the app's library it doesn't exist yet (the first onResume): CrashGuard::Begin reads
    // isBackground instead.
    static native void nativeForeground(boolean foreground);
    private static volatile boolean background = false;

    // the trace / tombstone Android keeps for a dead run: at most this much of it goes in a report (pick 8)
    private static final int TraceMax = 512 * 1024;
    private static final String Prefs = "duotone_reports";
    private static final String LastSeen = "exit_seen";

    private DuotoneReports() { }

    static void setForeground(boolean foreground)
    {
        background = !foreground;
        try { nativeForeground(foreground); } catch (UnsatisfiedLinkError e) { }
    }

    // CrashGuard::Begin (JNI): the activity is in the background now
    static boolean isBackground()
    {
        return background;
    }

    // ApplicationExitInfo's reason as the guard's word (CrashGuard::Classify)
    private static String reasonName(int reason)
    {
        switch (reason)
        {
        case ApplicationExitInfo.REASON_EXIT_SELF: return "exit-self";
        case ApplicationExitInfo.REASON_SIGNALED: return "signaled";
        case ApplicationExitInfo.REASON_LOW_MEMORY: return "low-memory";
        case ApplicationExitInfo.REASON_CRASH: return "crash";
        case ApplicationExitInfo.REASON_CRASH_NATIVE: return "crash-native";
        case ApplicationExitInfo.REASON_ANR: return "anr";
        case ApplicationExitInfo.REASON_INITIALIZATION_FAILURE: return "initialization-failure";
        case ApplicationExitInfo.REASON_PERMISSION_CHANGE: return "permission-change";
        case ApplicationExitInfo.REASON_EXCESSIVE_RESOURCE_USAGE: return "excessive-resource-usage";
        case ApplicationExitInfo.REASON_USER_REQUESTED: return "user-requested";
        case ApplicationExitInfo.REASON_USER_STOPPED: return "user-stopped";
        case ApplicationExitInfo.REASON_DEPENDENCY_DIED: return "dependency-died";
        case ApplicationExitInfo.REASON_OTHER: return "other";
        case 14: return "freezer";                // (REASON_FREEZER, Android 13)
        case 15: return "package-state-change";   // (REASON_PACKAGE_STATE_CHANGE, Android 14)
        case 16: return "package-updated";        // (REASON_PACKAGE_UPDATED, Android 14)
        default: return "unknown";
        }
    }

    // Writes Android's record of each earlier run that ended since the last start into that run's
    // folder. Only runs that left a folder count (a clean quit removes its own). Never throws: a
    // report is a help, never a reason for the app not to start.
    static void recordExits(Context ctx)
    {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return;   // (Android 11+)
        try
        {
            File data = ctx.getExternalFilesDir(null);
            ActivityManager am = (ActivityManager) ctx.getSystemService(Context.ACTIVITY_SERVICE);
            if (data == null || am == null) return;
            SharedPreferences prefs = ctx.getSharedPreferences(Prefs, Context.MODE_PRIVATE);
            final long seen = prefs.getLong(LastSeen, 0);
            long newest = seen;
            List<ApplicationExitInfo> exits = am.getHistoricalProcessExitReasons(ctx.getPackageName(), 0, 5);
            for (ApplicationExitInfo e : exits)
            {
                newest = Math.max(newest, e.getTimestamp());
                if (e.getTimestamp() <= seen) continue;
                File run = runOf(new File(data, "crash"), e.getPid(), e.getTimestamp());
                if (run != null) writeExit(run, e);
            }
            if (newest != seen) prefs.edit().putLong(LastSeen, newest).apply();
        }
        catch (Exception e) { }
    }

    // The run folder of process `pid` that ended at `ended`: run-<pid>-<start ms> (DeadRuns::RunName),
    // the latest one started before then (the system may give a later process the same id)
    private static File runOf(File crash, int pid, long ended)
    {
        File[] runs = crash.listFiles();
        if (runs == null) return null;
        final String prefix = "run-" + pid + "-";
        File best = null;
        long bestStart = -1;
        for (File f : runs)
        {
            String name = f.getName();
            if (!f.isDirectory() || !name.startsWith(prefix)) continue;
            long start;
            try { start = Long.parseLong(name.substring(prefix.length())); } catch (NumberFormatException x) { continue; }
            if (start <= ended && start > bestStart) { best = f; bestStart = start; }
        }
        return best;
    }

    private static void writeExit(File run, ApplicationExitInfo e) throws java.io.IOException
    {
        final String reason = reasonName(e.getReason());
        StringBuilder s = new StringBuilder();
        s.append("reason: ").append(reason).append('\n');
        s.append("status: ").append(e.getStatus()).append('\n');
        s.append("importance: ").append(e.getImportance() <= ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND
                                            ? "foreground" : "background (" + e.getImportance() + ")").append('\n');
        s.append("description: ").append(e.getDescription() == null ? "" : e.getDescription().replace('\n', ' ')).append('\n');
        SimpleDateFormat utc = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.ROOT);
        utc.setTimeZone(TimeZone.getTimeZone("UTC"));
        s.append("when: ").append(utc.format(new Date(e.getTimestamp()))).append('\n');
        s.append("pss_kb: ").append(e.getPss()).append('\n');
        s.append("rss_kb: ").append(e.getRss()).append('\n');
        try (OutputStream out = new FileOutputStream(new File(run, "exit-info.txt")))
        {
            out.write(s.toString().getBytes(StandardCharsets.UTF_8));
        }
        // the threads' stacks of an ANR (text) / a native crash's tombstone (Android 12+, protobuf)
        try (InputStream in = e.getTraceInputStream())
        {
            if (in == null) return;
            String name = e.getReason() == ApplicationExitInfo.REASON_CRASH_NATIVE ? "tombstone.pb" : "exit-trace.txt";
            try (OutputStream out = new FileOutputStream(new File(run, name)))
            {
                byte[] buf = new byte[16384];
                int total = 0, n;
                while (total < TraceMax && (n = in.read(buf, 0, Math.min(buf.length, TraceMax - total))) > 0)
                {
                    out.write(buf, 0, n);
                    total += n;
                }
            }
        }
    }

    // "key: value" lines; DeviceInfo.cpp keeps only the keys on its list (DeviceInfo::Keys)
    static String deviceInfo(Context ctx)
    {
        StringBuilder s = new StringBuilder();
        try
        {
            line(s, "maker", Build.MANUFACTURER);
            line(s, "model", Build.MODEL);
            line(s, "android", Build.VERSION.RELEASE);
            line(s, "sdk", String.valueOf(Build.VERSION.SDK_INT));
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S)
                line(s, "soc", Build.SOC_MANUFACTURER + " " + Build.SOC_MODEL);
            line(s, "abi", Build.SUPPORTED_ABIS.length > 0 ? Build.SUPPORTED_ABIS[0] : "");
            ActivityManager am = (ActivityManager) ctx.getSystemService(Context.ACTIVITY_SERVICE);
            if (am != null)
            {
                ActivityManager.MemoryInfo m = new ActivityManager.MemoryInfo();
                am.getMemoryInfo(m);
                line(s, "ram_total_mb", String.valueOf(m.totalMem / (1024 * 1024)));
                line(s, "ram_free_mb", String.valueOf(m.availMem / (1024 * 1024)));
                line(s, "low_memory", m.lowMemory ? "yes" : "no");
                line(s, "low_memory_threshold_mb", String.valueOf(m.threshold / (1024 * 1024)));
            }
            PowerManager pm = (PowerManager) ctx.getSystemService(Context.POWER_SERVICE);
            if (pm != null)
            {
                line(s, "battery_saver", pm.isPowerSaveMode() ? "on" : "off");
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) line(s, "thermal", thermalName(pm.getCurrentThermalStatus()));
            }
        }
        catch (Exception e) { }
        return s.toString();
    }

    private static String thermalName(int status)
    {
        switch (status)
        {
        case PowerManager.THERMAL_STATUS_NONE: return "none";
        case PowerManager.THERMAL_STATUS_LIGHT: return "light";
        case PowerManager.THERMAL_STATUS_MODERATE: return "moderate";
        case PowerManager.THERMAL_STATUS_SEVERE: return "severe";
        case PowerManager.THERMAL_STATUS_CRITICAL: return "critical";
        case PowerManager.THERMAL_STATUS_EMERGENCY: return "emergency";
        case PowerManager.THERMAL_STATUS_SHUTDOWN: return "shutdown";
        default: return String.valueOf(status);
        }
    }

    private static void line(StringBuilder s, String key, String value)
    {
        s.append(key).append(": ").append(value == null ? "" : value.replace('\n', ' ').trim()).append('\n');
    }

    // The share sheet for one .duoreport; false when it can't (the file outside build/debug/, no app
    // to take it): the page then says where the file is.
    static boolean share(Context ctx, String path)
    {
        try
        {
            Uri uri = FileProvider.getUriForFile(ctx, ctx.getPackageName() + ".reports", new File(path));
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("application/zip");
            send.putExtra(Intent.EXTRA_STREAM, uri);
            send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            Intent chooser = Intent.createChooser(send, "Send the report");
            if (!(ctx instanceof Activity)) chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            ctx.startActivity(chooser);
            return true;
        }
        catch (Exception e)
        {
            return false;
        }
    }
}

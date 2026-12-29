package org.ironsignal.game;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.ActivityNotFoundException;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInstaller;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.util.Log;
import android.view.WindowManager;

import java.io.IOException;
import java.io.OutputStream;
import java.net.URL;
import java.util.function.Consumer;
import java.util.regex.Pattern;

/**
 * Replaces this app by a newer one: fetches the file and hands it to Android, which only takes it with the same application id and the
 * same signature. The player allows this app once to install apps. After that Android 12 and newer replace it without a question, older
 * ones ask every time. When it works, Android ends this process, so there is no message for success.
 *
 * Everything but the download runs on the main thread.
 */
final class Updater {
    /** What the page hears besides the progress from 0 to 1, see js/platform.js. */
    static final String PERMISSION = "permission", INSTALLING = "installing", FAILED = "failed", STOPPED = "stopped";

    private static final String TAG = "Updater";
    private static final Pattern RELEASE = Pattern.compile("https://github\\.com/[\\w.-]+/[\\w.-]+/releases/download/[\\w.-]+/[\\w.-]+\\.apk");
    private static final String RESULT = "org.ironsignal.game.UPDATE_RESULT";
    private static final String RUN = "run";

    private final Activity activity;
    private final String files;
    private final Consumer<String> report;
    private final BroadcastReceiver results = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            onResult(intent);
        }
    };

    /** Counts the attempts. What belongs to an older one than this is out of date. */
    private volatile int run;
    private boolean isResumed;
    private int session = -1;
    /** Something that needs this app in front: Android starts no window from behind, and asks about nothing there. */
    private Runnable waiting;
    private String url;
    private long size;
    /** The settings are to open, or are open: the answer is there when this app comes back from behind. */
    private boolean isAsking, wasBehind;

    Updater(Activity activity, String files, Consumer<String> report) {
        this.activity = activity;
        this.files = files;
        this.report = report;
        IntentFilter filter = new IntentFilter(RESULT);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            activity.registerReceiver(results, filter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            // Without the flag others could send this too. Then an update stops, no more.
            activity.registerReceiver(results, filter);
        }
        // What an attempt left behind that ended with the app.
        PackageInstaller installer = installer();
        for (PackageInstaller.SessionInfo old : installer.getMySessions()) {
            abandon(installer, old.getSessionId());
        }
    }

    void start(String address, long bytes) {
        stop();
        if (!(RELEASE.matcher(address).matches() || (!files.isEmpty() && address.startsWith(files + "/app/"))) || !address.startsWith("https://") || bytes <= 0) {
            report.accept(FAILED);
            return;
        }
        url = address;
        size = bytes;
        if (activity.getPackageManager().canRequestPackageInstalls()) {
            download();
            return;
        }
        report.accept(PERMISSION);
        try {
            activity.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + activity.getPackageName())));
            isAsking = true;
            wasBehind = false;
        } catch (ActivityNotFoundException e) {
            report.accept(FAILED);
        }
    }

    void stop() {
        run++;
        waiting = null;
        isAsking = false;
        activity.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (session >= 0) {
            abandon(installer(), session);
            session = -1;
        }
    }

    void onResume() {
        isResumed = true;
        if (isAsking) {
            if (!wasBehind) {
                return;
            }
            isAsking = false;
            if (activity.getPackageManager().canRequestPackageInstalls()) {
                download();
            } else {
                report.accept(STOPPED);
            }
        } else if (waiting != null) {
            Runnable next = waiting;
            waiting = null;
            next.run();
        }
    }

    void onPause() {
        isResumed = false;
        wasBehind = true;
    }

    void close() {
        stop();
        activity.unregisterReceiver(results);
    }

    private void inFront(Runnable work) {
        if (isResumed) {
            work.run();
        } else {
            waiting = work;
        }
    }

    private PackageInstaller installer() {
        return activity.getPackageManager().getPackageInstaller();
    }

    private static void abandon(PackageInstaller installer, int id) {
        try {
            installer.abandonSession(id);
        } catch (SecurityException e) {
            // Already over.
        }
    }

    private void download() {
        int mine = run;
        int id;
        try {
            PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
            params.setAppPackageName(activity.getPackageName());
            params.setSize(size);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
            }
            id = installer().createSession(params);
        } catch (IOException | RuntimeException e) {
            fail(mine, e);
            return;
        }
        session = id;
        activity.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        report.accept("0");
        PackageInstaller installer = installer();
        Thread thread = new Thread(() -> {
            try (PackageInstaller.Session target = installer.openSession(id)) {
                try (OutputStream out = target.openWrite("app", 0, size)) {
                    int[] shown = {0};
                    Download.load(new URL(url), size, out, done -> {
                        int part = (int) (done * 100 / size);
                        if (part > shown[0]) {
                            shown[0] = part;
                            activity.runOnUiThread(() -> {
                                if (mine == run) {
                                    report.accept(String.valueOf(part / 100.0));
                                }
                            });
                        }
                    }, () -> mine != run, 2000);
                    target.fsync(out);
                }
                activity.runOnUiThread(() -> {
                    if (mine == run) {
                        inFront(() -> install(mine, id));
                    }
                });
            } catch (IOException | RuntimeException e) {
                activity.runOnUiThread(() -> fail(mine, e));
            }
        }, "update");
        thread.setDaemon(true);
        thread.start();
    }

    private void install(int mine, int id) {
        report.accept(INSTALLING);
        // Android fills in the result, so it has to be mutable.
        int flags = PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S ? PendingIntent.FLAG_MUTABLE : 0);
        Intent result = new Intent(RESULT).setPackage(activity.getPackageName()).putExtra(RUN, mine);
        try (PackageInstaller.Session target = installer().openSession(id)) {
            target.commit(PendingIntent.getBroadcast(activity, id, result, flags).getIntentSender());
        } catch (IOException | RuntimeException e) {
            fail(mine, e);
        }
    }

    private void onResult(Intent intent) {
        int mine = intent.getIntExtra(RUN, -1);
        if (mine != run) {
            return;
        }
        int status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent question = intent.getParcelableExtra(Intent.EXTRA_INTENT);
            inFront(() -> {
                try {
                    activity.startActivity(question);
                } catch (RuntimeException e) {
                    fail(mine, e);
                }
            });
        } else if (status == PackageInstaller.STATUS_FAILURE_ABORTED) {
            stop();
            report.accept(STOPPED);
        } else if (status != PackageInstaller.STATUS_SUCCESS) {
            fail(mine, new IOException(status + " " + intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE)));
        }
    }

    private void fail(int mine, Exception problem) {
        if (mine == run) {
            Log.w(TAG, "No update", problem);
            stop();
            report.accept(FAILED);
        }
    }
}

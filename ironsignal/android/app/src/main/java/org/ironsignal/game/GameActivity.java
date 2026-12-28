package org.ironsignal.game;

import android.content.Intent;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.view.DisplayCutout;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLActivity;

import java.io.File;

/** Hosts the engine: fullscreen, landscape, screen kept on. */
public class GameActivity extends SDLActivity {
    static final String ARGUMENTS = "arguments";

    private final Rect cutout = new Rect();
    private boolean isReported;
    private LaterFiles later;

    /** What the lobby wants the engine to do; nothing for the main menu. */
    @Override
    protected String[] getArguments() {
        String[] list = getIntent().getStringArrayExtra(ARGUMENTS);
        if (list == null) {
            return new String[0];
        }
        list = list.clone();
        for (int i = 0; i < list.length; i++) {
            if (list[i].startsWith("-RELAY:wss://")) {
                try {
                    list[i] = "-RELAY:" + TlsTunnel.open(list[i].substring("-RELAY:".length()));
                } catch (Exception e) {
                    // Never without encryption. The engine reports that it has no connection.
                    list[i] = "-RELAY:ws://127.0.0.1:1";
                }
            }
        }
        return list;
    }

    /** Called from native code at the end of a match of the lobby, right before the process ends. */
    @SuppressWarnings("unused")
    public void matchEnded(String reason) {
        isReported = true;
        startActivity(new Intent(this, LobbyActivity.class).putExtra(LobbyActivity.ENDED, reason));
    }

    /** Called from native code for music and texts that the package leaves out. */
    @SuppressWarnings("unused")
    public synchronized int fetchLater(String path) {
        if (later == null) {
            String files = getString(R.string.game_files);
            later = new LaterFiles(files.startsWith("https://") ? files : "", new File(getFilesDir(), "gamedata"));
        }
        return later.fetch(path);
    }

    @Override
    public void finish() {
        if (!isReported) {
            isReported = true;
            Intent lobby = new Intent(this, LobbyActivity.class);
            if (getIntent().hasExtra(ARGUMENTS)) {
                lobby.putExtra(LobbyActivity.ENDED, "EXIT");
            }
            startActivity(lobby);
        }
        super.finish();
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"c++_shared", "SDL2", "openal", "vanillara"};
    }

    @Override
    protected String getMainSharedObject() {
        // By name: the libraries stay inside the APK (16 KB aligned, not extracted).
        return "libvanillara.so";
    }

    @Override
    protected String getMainFunction() {
        // startup.cpp defines SDL_MAIN_HANDLED, so the symbol keeps the name main.
        return "main";
    }

    /** Opens the data import screen; also meant to be called from native code. */
    public static void openImportScreen() {
        if (mSingleton != null) {
            mSingleton.runOnUiThread(() -> mSingleton.startActivity(new Intent(mSingleton, ImportActivity.class)));
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (mBrokenLibraries) {
            return;
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        mLayout.setBackgroundColor(0xff000000);
        mLayout.setOnApplyWindowInsetsListener((view, insets) -> {
            cutout.setEmpty();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                DisplayCutout c = insets.getDisplayCutout();
                if (c != null) {
                    cutout.set(c.getSafeInsetLeft(), c.getSafeInsetTop(), c.getSafeInsetRight(), c.getSafeInsetBottom());
                }
            }
            view.post(this::fitSurface);
            return insets;
        });
        mLayout.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> v.post(this::fitSurface));
        hideSystemBars();
    }

    private void fitSurface() {
        if (mSurface == null || mLayout == null) {
            return;
        }
        int availW = mLayout.getWidth() - cutout.left - cutout.right;
        int availH = mLayout.getHeight() - cutout.top - cutout.bottom;
        if (availW <= 0 || availH <= 0) {
            return;
        }
        // The battlefield fills any landscape shape; only the cutout is kept free.
        int w = availW;
        int h = availH;
        int left = cutout.left;
        int top = cutout.top;

        ViewGroup.LayoutParams old = mSurface.getLayoutParams();
        if (old instanceof RelativeLayout.LayoutParams) {
            RelativeLayout.LayoutParams p = (RelativeLayout.LayoutParams) old;
            if (p.width == w && p.height == h && p.leftMargin == left && p.topMargin == top) {
                return;
            }
        }
        RelativeLayout.LayoutParams params = new RelativeLayout.LayoutParams(w, h);
        params.leftMargin = left;
        params.topMargin = top;
        mSurface.setLayoutParams(params);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();
        }
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = getWindow().getDecorView().getWindowInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    @Override
    protected void onDestroy() {
        boolean finishing = isFinishing();
        super.onDestroy();
        if (finishing) {
            // The engine's globals cannot be initialised twice in one process.
            android.os.Process.killProcess(android.os.Process.myPid());
        }
    }
}

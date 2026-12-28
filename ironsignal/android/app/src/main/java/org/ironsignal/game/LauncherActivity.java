package org.ironsignal.game;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.TextView;

/** Installs or updates the game data, then opens the lobby. */
public class LauncherActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        final TextView text = new TextView(this);
        text.setGravity(Gravity.CENTER);
        text.setPadding(64, 64, 64, 64);
        text.setText(R.string.preparing);
        setContentView(text);

        new Thread(() -> {
            try {
                AssetInstaller.install(name -> getAssets().open("gamedata/" + name), getFilesDir());
                runOnUiThread(() -> {
                    if (!isFinishing() && !isDestroyed()) {
                        startActivity(new Intent(this, LobbyActivity.class));
                        finish();
                    }
                });
            } catch (Exception e) {
                runOnUiThread(() -> text.setText(getString(R.string.prepare_failed, String.valueOf(e.getMessage()))));
            }
        }, "install-data").start();
    }
}

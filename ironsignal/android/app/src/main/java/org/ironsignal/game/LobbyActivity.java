package org.ironsignal.game;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/** Shows the start page and the online lobby: the page of ironsignal/lobby, from the app itself. */
public class LobbyActivity extends Activity {
    static final String ENDED = "ended";

    /** Reserved for content of apps, never on the network. The online server has to allow this origin. */
    private static final String HOST = "appassets.androidplatform.net";
    private static final Map<String, String> TYPES = Map.of("html", "text/html", "css", "text/css", "js", "text/javascript",
            "json", "application/json", "svg", "image/svg+xml", "png", "image/png", "jpg", "image/jpeg", "woff2", "font/woff2", "mp3", "audio/mpeg");

    private final List<String> waiting = new ArrayList<>();
    private WebView page;
    private Updater updater;
    private boolean isReady;

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        updater = new Updater(this, files(), state -> tell("update", state));
        page = new WebView(this);
        page.setBackgroundColor(0xff14171c);
        WebSettings settings = page.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true);
        settings.setAllowFileAccess(false);
        settings.setAllowContentAccess(false);
        settings.setGeolocationEnabled(false);
        settings.setTextZoom(Math.min(settings.getTextZoom(), 130)); // Larger letters do not fit on a phone held across.
        page.addJavascriptInterface(new Bridge(), "IronSignalApp");
        page.setWebViewClient(new Client());

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xff14171c);
        root.addView(page);
        root.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                Insets free = insets.getInsets(WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars() | WindowInsets.Type.ime());
                view.setPadding(free.left, free.top, free.right, free.bottom);
                return WindowInsets.CONSUMED;
            }
            view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                    insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            return insets.consumeSystemWindowInsets();
        });
        setContentView(root);
        page.loadUrl("https://" + HOST + "/index.html");
        handle(getIntent());
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        handle(intent);
    }

    /** The page asks for missions that were won meanwhile. */
    @Override
    protected void onResume() {
        super.onResume();
        tell("resumed", "");
        updater.onResume();
    }

    @Override
    protected void onPause() {
        updater.onPause();
        super.onPause();
    }

    /** Where music/, story/ and app/ lie. */
    private String files() {
        String files = getString(R.string.game_files);
        return files.endsWith("/") ? files.substring(0, files.length() - 1) : files;
    }

    private void handle(Intent intent) {
        Uri data = intent.getData();
        if (data != null && "ironsignal".equals(data.getScheme()) && "auth".equals(data.getHost())) {
            tell("login", data.getEncodedQuery() == null ? "" : data.getEncodedQuery());
            intent.setData(null);
        } else if (intent.hasExtra(ENDED)) {
            tell("ended", String.valueOf(intent.getStringExtra(ENDED)));
            intent.removeExtra(ENDED);
        }
    }

    /** Passes an event to the page, as soon as it listens. */
    private void tell(String name, String text) {
        waiting.add("window.ironSignalEvent(" + JSONObject.quote(name) + "," + JSONObject.quote(text) + ")");
        flush();
    }

    private void flush() {
        if (isReady) {
            for (String call : waiting) {
                page.evaluateJavascript(call, null);
            }
            waiting.clear();
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus && Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = getWindow().getDecorView().getWindowInsetsController();
            if (controller != null) {
                controller.setSystemBarsAppearance(0, WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS);
            }
        }
    }

    @Override
    protected void onDestroy() {
        updater.close();
        page.destroy();
        super.onDestroy();
    }

    private final class Client extends WebViewClient {
        @Override
        public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
            Uri url = request.getUrl();
            if (!HOST.equals(url.getHost())) {
                return null;
            }
            String path = url.getPath() == null ? "" : url.getPath();
            String type = TYPES.get(path.substring(path.lastIndexOf('.') + 1));
            if (type != null && !path.contains("..")) {
                try {
                    return new WebResourceResponse(type, type.startsWith("text/") ? "utf-8" : null, getAssets().open("lobby" + path));
                } catch (IOException e) {
                    // Not there.
                }
            }
            return new WebResourceResponse("text/plain", "utf-8", 404, "Not Found", Map.of(), new ByteArrayInputStream(new byte[0]));
        }

        /** The bridge must not reach any other page. */
        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            return !HOST.equals(request.getUrl().getHost());
        }
    }

    /** What the page may ask for, see js/platform.js. Called on a thread of the WebView. */
    private final class Bridge {
        @JavascriptInterface
        public void ready() {
            runOnUiThread(() -> {
                isReady = true;
                flush();
            });
        }

        @JavascriptInterface
        public String defaultServer() {
            return getString(R.string.default_server);
        }

        /** Where music/, story/ and app/ lie. */
        @JavascriptInterface
        public String files() {
            return LobbyActivity.this.files();
        }

        @JavascriptInterface
        public void play(String list) throws JSONException {
            JSONArray values = new JSONArray(list);
            Intent game = new Intent(LobbyActivity.this, GameActivity.class);
            if (values.length() > 0) {
                String[] arguments = new String[values.length()];
                for (int i = 0; i < arguments.length; i++) {
                    arguments[i] = values.getString(i);
                }
                game.putExtra(GameActivity.ARGUMENTS, arguments);
            }
            runOnUiThread(() -> startActivity(game));
        }

        @JavascriptInterface
        public String readSettings() throws IOException {
            return AssetInstaller.readSettings(getFilesDir());
        }

        @JavascriptInterface
        public void writeSettings(String text) throws IOException {
            AssetInstaller.writeSettings(getFilesDir(), text);
        }

        /** The missions that the engine has written down since the last call, see Record_Victory in campaign.cpp. */
        @JavascriptInterface
        public String takeWon() {
            File list = new File(getFilesDir(), "user/progress.txt");
            File taken = new File(getFilesDir(), "user/progress.taken");
            if (!taken.exists() && !list.renameTo(taken)) {
                return "";
            }
            try {
                return new String(Files.readAllBytes(taken.toPath()), StandardCharsets.US_ASCII);
            } catch (IOException e) {
                return "";
            } finally {
                taken.delete();
            }
        }

        /** Google does not allow signing in inside a WebView, so the browser of the device has to do it. */
        @JavascriptInterface
        public void openLogin(String url) {
            Uri address = Uri.parse(url);
            if (!"https".equals(address.getScheme())) {
                return;
            }
            Bundle tab = new Bundle();
            tab.putBinder("android.support.customtabs.extra.SESSION", null); // Shown as a tab above the app, where supported.
            open(new Intent(Intent.ACTION_VIEW, address).putExtras(tab));
        }

        /** The number of this app, to notice a newer one. */
        @JavascriptInterface
        public int version() {
            try {
                return getPackageManager().getPackageInfo(getPackageName(), 0).versionCode;
            } catch (PackageManager.NameNotFoundException e) {
                throw new IllegalStateException(e); // The app itself is always there.
            }
        }

        /** Fetches a newer app and installs it. The page hears "update" with what Updater reports. */
        @JavascriptInterface
        public void update(String url, String size) {
            runOnUiThread(() -> updater.start(url, Long.parseLong(size)));
        }

        @JavascriptInterface
        public void stopUpdate() {
            runOnUiThread(updater::stop);
        }

        @JavascriptInterface
        public void openPage(String url) {
            Uri address = Uri.parse(url);
            if ("https".equals(address.getScheme())) {
                runOnUiThread(() -> {
                    try {
                        startActivity(new Intent(Intent.ACTION_VIEW, address));
                    } catch (ActivityNotFoundException e) {
                        Toast.makeText(LobbyActivity.this, R.string.no_browser, Toast.LENGTH_LONG).show();
                    }
                });
            }
        }

        @JavascriptInterface
        public void share(String text) {
            open(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text), null));
        }

        @JavascriptInterface
        public void copy(String text) {
            runOnUiThread(() -> getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("Iron Signal", text)));
        }

        private void open(Intent intent) {
            runOnUiThread(() -> {
                try {
                    startActivity(intent);
                } catch (ActivityNotFoundException e) {
                    tell("login", "error=login_failed");
                }
            });
        }
    }
}

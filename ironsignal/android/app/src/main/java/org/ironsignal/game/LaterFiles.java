package org.ironsignal.game;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Fetches music and texts read aloud from the online server when the engine asks for them, and keeps them next to the game data.
 * The game never waits: without a connection it plays what is there.
 */
final class LaterFiles {
    /** The same numbers as in redalert/later.h. */
    static final int COMING = 0;
    static final int HERE = 1;
    static final int NONE = 2;

    private static final int LARGEST = 32 << 20;
    private static final long PAUSE = 60_000_000_000L;

    private final String server;
    private final File folder;
    private final Map<String, Integer> states = new HashMap<>();
    private final Map<String, Long> failures = new HashMap<>();
    private final ExecutorService worker = Executors.newSingleThreadExecutor(task -> {
        Thread thread = new Thread(task, "later");
        thread.setDaemon(true);
        return thread;
    });

    LaterFiles(String server, File folder) {
        this.server = server.endsWith("/") ? server.substring(0, server.length() - 1) : server;
        this.folder = folder;
    }

    synchronized int fetch(String path) {
        if (server.isEmpty() || !path.matches("(music|story)/[a-z0-9_]+\\.aud")) {
            return NONE;
        }
        File target = new File(folder, path.substring(path.indexOf('/') + 1));
        Integer state = states.get(path);
        if (state != null && (state != NONE || System.nanoTime() - failures.get(path) < PAUSE)) {
            return state;
        }
        if (target.isFile()) {
            return HERE;
        }
        states.put(path, COMING);
        worker.execute(() -> {
            boolean isHere = false;
            try {
                load(new URL(server + "/" + path), target);
                isHere = true;
            } catch (IOException e) {
                System.err.println("Later: " + path + ": " + e);
            }
            synchronized (this) {
                states.put(path, isHere ? HERE : NONE);
                failures.put(path, System.nanoTime());
            }
        });
        return COMING;
    }

    private static void load(URL url, File target) throws IOException {
        HttpURLConnection connection = (HttpURLConnection) url.openConnection();
        // The name appears only when the file is complete.
        File part = new File(target.getPath() + ".part");
        try {
            connection.setConnectTimeout(10_000);
            connection.setReadTimeout(15_000);
            connection.setInstanceFollowRedirects(false);
            // Otherwise the length would be unknown.
            connection.setRequestProperty("Accept-Encoding", "identity");
            if (connection.getResponseCode() != HttpURLConnection.HTTP_OK) {
                throw new IOException("answer " + connection.getResponseCode());
            }
            long expected = connection.getContentLengthLong();
            long size = 0;
            try (InputStream in = connection.getInputStream(); OutputStream out = new FileOutputStream(part)) {
                byte[] buffer = new byte[65536];
                for (int n; (n = in.read(buffer)) > 0; ) {
                    size += n;
                    if (size > LARGEST) {
                        throw new IOException("too large");
                    }
                    out.write(buffer, 0, n);
                }
            }
            if (size == 0 || (expected >= 0 && size != expected)) {
                throw new IOException("incomplete: " + size + " of " + expected);
            }
            if (!part.renameTo(target)) {
                throw new IOException("cannot write " + target);
            }
        } finally {
            connection.disconnect();
            part.delete();
        }
    }
}

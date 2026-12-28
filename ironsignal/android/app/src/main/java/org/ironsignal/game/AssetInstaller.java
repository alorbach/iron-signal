package org.ironsignal.game;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Copies the packaged game data to internal storage. The manifest doubles as
 * version stamp: a different manifest replaces the whole data folder.
 * Folder names must stay lower case, the engine lower-cases the paths it opens.
 */
final class AssetInstaller {
    static final String MANIFEST = "manifest.txt";

    interface Source {
        InputStream open(String name) throws IOException;
    }

    private AssetInstaller() {
    }

    static synchronized void install(Source source, File filesDir) throws IOException {
        byte[] manifest = readAll(source.open(MANIFEST));
        List<String[]> entries = parse(manifest);
        File target = new File(filesDir, "gamedata");
        writeDefaultIni(new File(filesDir, "user"));
        if (isCurrent(target, manifest, entries)) {
            return;
        }

        File staging = new File(filesDir, "gamedata.new");
        delete(staging);
        mkdirs(staging);
        for (String[] entry : entries) {
            File out = new File(staging, entry[0]);
            try (InputStream in = source.open(entry[0]); OutputStream os = new FileOutputStream(out)) {
                copy(in, os);
            }
            if (out.length() != Long.parseLong(entry[1])) {
                throw new IOException("wrong size: " + entry[0]);
            }
        }
        try (OutputStream os = new FileOutputStream(new File(staging, MANIFEST))) {
            os.write(manifest);
        }
        delete(target);
        if (!staging.renameTo(target)) {
            throw new IOException("cannot rename " + staging);
        }
    }

    private static List<String[]> parse(byte[] manifest) throws IOException {
        List<String[]> entries = new ArrayList<>();
        for (String line : new String(manifest, StandardCharsets.UTF_8).split("\n")) {
            String[] parts = line.trim().split(" ");
            if (parts.length != 3 || !parts[0].matches("[a-z0-9_][a-z0-9_.-]*")) {
                throw new IOException("bad manifest line: " + line);
            }
            entries.add(parts);
        }
        return entries;
    }

    private static boolean isCurrent(File target, byte[] manifest, List<String[]> entries) {
        try {
            byte[] installed = readAll(new FileInputStream(new File(target, MANIFEST)));
            if (!java.util.Arrays.equals(installed, manifest)) {
                return false;
            }
        } catch (IOException e) {
            return false;
        }
        for (String[] entry : entries) {
            if (new File(target, entry[0]).length() != Long.parseLong(entry[1])) {
                return false;
            }
        }
        return true;
    }

    /** Settings for touch screens; written once, the player's changes survive updates. */
    private static void writeDefaultIni(File userDir) throws IOException {
        mkdirs(userDir);
        File ini = new File(userDir, "redalert.ini");
        if (ini.exists()) {
            return;
        }
        // RawInput off: a tap has to move the cursor to the tapped position.
        replace(ini, "[Intro]\nPlayIntro=no\n\n[Mouse]\nRawInput=no\n");
    }

    private static void replace(File ini, String text) throws IOException {
        File tmp = new File(ini.getPath() + ".tmp");
        try (OutputStream os = new FileOutputStream(tmp)) {
            os.write(text.getBytes(StandardCharsets.ISO_8859_1));
        }
        if (!tmp.renameTo(ini)) {
            throw new IOException("cannot write " + ini);
        }
    }

    /** The settings of the engine, for the lobby. */
    static synchronized String readSettings(File filesDir) throws IOException {
        File userDir = new File(filesDir, "user");
        writeDefaultIni(userDir);
        return new String(readAll(new FileInputStream(new File(userDir, "redalert.ini"))), StandardCharsets.ISO_8859_1);
    }

    static synchronized void writeSettings(File filesDir, String text) throws IOException {
        replace(new File(filesDir, "user/redalert.ini"), text);
    }

    private static void mkdirs(File dir) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) {
            throw new IOException("cannot create " + dir);
        }
    }

    private static void delete(File file) throws IOException {
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) {
                delete(child);
            }
        }
        if (file.exists() && !file.delete()) {
            throw new IOException("cannot delete " + file);
        }
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[65536];
        for (int n; (n = in.read(buffer)) > 0; ) {
            out.write(buffer, 0, n);
        }
    }

    private static byte[] readAll(InputStream in) throws IOException {
        try (InputStream stream = in) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            copy(stream, out);
            return out.toByteArray();
        }
    }
}

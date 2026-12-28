package org.ironsignal.game;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;

import org.junit.After;
import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public class LaterFilesTest {
    @Rule
    public final TemporaryFolder folder = new TemporaryFolder();
    private final byte[] song = new byte[200_000];
    private ServerSocket server;
    private LaterFiles later;

    @Before
    public void start() throws Exception {
        for (int i = 0; i < song.length; i++) {
            song[i] = (byte) (i * 7);
        }
        server = new ServerSocket(0, 5, InetAddress.getLoopbackAddress());
        Thread thread = new Thread(this::serve);
        thread.setDaemon(true);
        thread.start();
        later = new LaterFiles("http://127.0.0.1:" + server.getLocalPort() + "/", folder.getRoot());
    }

    @After
    public void stop() throws IOException {
        server.close();
    }

    /** Android's test classes have no HTTP server. This one knows map.aud, and breaks off in the middle of cut.aud. */
    private void serve() {
        while (!server.isClosed()) {
            try (Socket socket = server.accept()) {
                InputStream in = socket.getInputStream();
                StringBuilder request = new StringBuilder();
                for (int c; request.indexOf("\r\n\r\n") < 0 && (c = in.read()) >= 0; ) {
                    request.append((char) c);
                }
                boolean isCut = request.indexOf("GET /music/cut.aud ") == 0;
                boolean isKnown = isCut || request.indexOf("GET /music/map.aud ") == 0;
                String head = isKnown ? "HTTP/1.1 200 OK\r\nContent-Length: " + song.length : "HTTP/1.1 404 Not Found\r\nContent-Length: 0";
                OutputStream out = socket.getOutputStream();
                out.write((head + "\r\nConnection: close\r\n\r\n").getBytes(StandardCharsets.US_ASCII));
                if (isKnown) {
                    out.write(song, 0, isCut ? 1000 : song.length);
                }
                out.flush();
            } catch (IOException e) {
                // The next request, or the end of the test.
            }
        }
    }

    private int wait(String path) throws Exception {
        for (int i = 0; i < 500; i++) {
            int state = later.fetch(path);
            if (state != LaterFiles.COMING) {
                return state;
            }
            Thread.sleep(10);
        }
        return LaterFiles.COMING;
    }

    @Test
    public void bringsTheFile() throws Exception {
        assertEquals(LaterFiles.COMING, later.fetch("music/map.aud"));
        assertEquals(LaterFiles.HERE, wait("music/map.aud"));
        assertArrayEquals(song, Files.readAllBytes(new File(folder.getRoot(), "map.aud").toPath()));
        // The next start finds it without a connection.
        assertEquals(LaterFiles.HERE, new LaterFiles("http://127.0.0.1:1", folder.getRoot()).fetch("music/map.aud"));
    }

    @Test
    public void leavesNothingBehindWithoutTheFile() throws Exception {
        assertEquals(LaterFiles.NONE, wait("music/none.aud"));
        assertEquals(LaterFiles.NONE, wait("music/cut.aud"));
        assertEquals(0, folder.getRoot().list().length);
    }

    @Test
    public void staysInItsFolder() {
        assertEquals(LaterFiles.NONE, later.fetch("music/../redalert.mix"));
        assertEquals(LaterFiles.NONE, later.fetch("other/map.aud"));
        assertEquals(LaterFiles.NONE, new LaterFiles("", folder.getRoot()).fetch("music/map.aud"));
        assertFalse(new File(folder.getRoot(), "map.aud").exists());
    }
}

package org.ironsignal.game;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

public class DownloadTest {
    private final byte[] file = new byte[300_000];
    private final List<Integer> asked = new ArrayList<>();
    private ServerSocket server;
    /** Bytes that an answer brings before the connection breaks. 0: not even an answer. */
    private volatile int piece = file.length;
    private volatile String status;

    @Before
    public void start() throws IOException {
        for (int i = 0; i < file.length; i++) {
            file[i] = (byte) (i * 31 >> 3);
        }
        server = new ServerSocket(0, 5, InetAddress.getLoopbackAddress());
        Thread thread = new Thread(this::serve);
        thread.setDaemon(true);
        thread.start();
    }

    @After
    public void stop() throws IOException {
        server.close();
    }

    /** GitHub answers with the address of another server, so /release leads to /file. */
    private void serve() {
        while (!server.isClosed()) {
            try (Socket socket = server.accept()) {
                InputStream in = socket.getInputStream();
                StringBuilder request = new StringBuilder();
                for (int c; request.indexOf("\r\n\r\n") < 0 && (c = in.read()) >= 0; ) {
                    request.append((char) c);
                }
                OutputStream out = socket.getOutputStream();
                String head;
                int from = 0, length = 0;
                if (request.indexOf("GET /release ") == 0) {
                    head = "302 Found\r\nLocation: /file\r\nContent-Length: 0";
                } else {
                    int range = request.indexOf("Range: bytes=");
                    from = range < 0 ? 0 : Integer.parseInt(request.substring(range + 13, request.indexOf("-", range)));
                    asked.add(from);
                    if (piece == 0) {
                        continue;
                    }
                    length = status == null ? Math.min(piece, file.length - from) : 0;
                    head = status != null ? status + "\r\nContent-Length: 0"
                            : (from > 0 ? "206 Partial Content" : "200 OK") + "\r\nContent-Length: " + (file.length - from);
                }
                out.write(("HTTP/1.1 " + head + "\r\nConnection: close\r\n\r\n").getBytes(StandardCharsets.US_ASCII));
                out.write(file, from, length);
                out.flush();
            } catch (IOException e) {
                // The next request, or the end of the test.
            }
        }
    }

    private byte[] load(long size, int stopAt) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        Download.load(new URL("http://127.0.0.1:" + server.getLocalPort() + "/release"), size, out, done -> { }, () -> out.size() >= stopAt, 1);
        return out.toByteArray();
    }

    @Test
    public void followsTheReleaseAndGoesOnAfterABreak() throws IOException {
        piece = 110_000;
        assertArrayEquals(file, load(file.length, Integer.MAX_VALUE));
        assertEquals(List.of(0, 110_000, 220_000), asked);
    }

    @Test
    public void givesUpWithoutConnection() {
        piece = 0;
        assertThrows(IOException.class, () -> load(file.length, Integer.MAX_VALUE));
        assertTrue(asked.size() >= 5);
    }

    @Test
    public void takesNoOtherFile() {
        assertThrows(IOException.class, () -> load(file.length - 1, Integer.MAX_VALUE));
        status = "404 Not Found";
        assertThrows(IOException.class, () -> load(file.length, Integer.MAX_VALUE));
        assertEquals(2, asked.size());
    }

    @Test
    public void stops() {
        assertThrows(IOException.class, () -> load(file.length, 1));
        assertEquals(1, asked.size());
    }
}

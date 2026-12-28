package org.ironsignal.game;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertThrows;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

import java.io.IOException;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URI;
import java.nio.charset.StandardCharsets;

public class TlsTunnelTest {
    private static final String REQUEST = "GET /v1/play HTTP/1.1\r\nHost: 127.0.0.1:1234\r\nUpgrade: websocket\r\n\r\n";

    @Test
    public void passesBothDirectionsAndNamesTheServer() throws Exception {
        try (ServerSocket server = new ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"))) {
            String[] asked = new String[1];
            URI local = URI.create(TlsTunnel.open("wss://game.example.org:8443/v1/play", (host, port) -> {
                asked[0] = host + ":" + port;
                return new Socket("127.0.0.1", server.getLocalPort());
            }));
            assertEquals("ws", local.getScheme());
            assertEquals("/v1/play", local.getPath());
            for (int round = 0; round < 2; round++) { // The engine may connect again.
                try (Socket engine = new Socket("127.0.0.1", local.getPort())) {
                    engine.getOutputStream().write((REQUEST + "more").getBytes(StandardCharsets.ISO_8859_1));
                    try (Socket remote = server.accept()) {
                        String header = new String(TlsTunnel.readHeader(remote.getInputStream()), StandardCharsets.ISO_8859_1);
                        assertTrue(header, header.contains("\r\nHost: game.example.org:8443\r\nUpgrade: websocket\r\n"));
                        assertEquals("more", new String(remote.getInputStream().readNBytes(4), StandardCharsets.ISO_8859_1));
                        remote.getOutputStream().write(new byte[] {1, 2, 3});
                        assertEquals(3, engine.getInputStream().readNBytes(3).length);
                    }
                    assertEquals(-1, engine.getInputStream().read()); // The end is passed on as well.
                }
            }
            assertEquals("game.example.org:8443", asked[0]);
        }
    }

    @Test
    public void refusesOtherAddresses() {
        assertThrows(IOException.class, () -> TlsTunnel.open("ws://game.example.org/"));
    }

    @Test
    public void closesWhenTheServerIsNotReachable() throws Exception {
        URI local = URI.create(TlsTunnel.open("wss://game.example.org", (host, port) -> {
            throw new IOException("no route");
        }));
        try (Socket engine = new Socket("127.0.0.1", local.getPort())) {
            assertEquals(-1, engine.getInputStream().read());
        }
    }
}

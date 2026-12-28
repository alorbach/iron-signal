package org.ironsignal.game;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URI;
import java.nio.charset.StandardCharsets;

import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;

/**
 * Lets the engine, which only speaks ws://, reach a server behind wss://. The engine connects to a port on this device;
 * from here on the connection is encrypted and the certificate is checked by the system.
 */
final class TlsTunnel {
    private static final int TIMEOUT = 10_000;
    private static final int MAX_HEADER = 8192;

    interface Connector {
        Socket connect(String host, int port) throws IOException;
    }

    private final String host;
    private final int port;
    private final Connector connector;
    private final ServerSocket server;

    private TlsTunnel(String host, int port, Connector connector) throws IOException {
        this.host = host;
        this.port = port;
        this.connector = connector;
        server = new ServerSocket(0, 2, InetAddress.getByName("127.0.0.1"));
    }

    /** Returns the ws:// address that takes the place of the given wss:// address. */
    static String open(String address) throws IOException {
        return open(address, TlsTunnel::connectSecurely);
    }

    static String open(String address, Connector connector) throws IOException {
        URI uri = URI.create(address);
        if (!"wss".equals(uri.getScheme()) || uri.getHost() == null) {
            throw new IOException("not a wss address");
        }
        TlsTunnel tunnel = new TlsTunnel(uri.getHost(), uri.getPort() == -1 ? 443 : uri.getPort(), connector);
        start(tunnel::accept);
        String path = uri.getRawPath() == null ? "" : uri.getRawPath();
        return "ws://127.0.0.1:" + tunnel.server.getLocalPort() + path;
    }

    private static Socket connectSecurely(String host, int port) throws IOException {
        Socket plain = new Socket();
        try {
            plain.connect(new InetSocketAddress(host, port), TIMEOUT);
            plain.setSoTimeout(TIMEOUT);
            SSLSocket secure = (SSLSocket) ((SSLSocketFactory) SSLSocketFactory.getDefault()).createSocket(plain, host, port, true);
            SSLParameters parameters = secure.getSSLParameters();
            parameters.setEndpointIdentificationAlgorithm("HTTPS"); // Without it any valid certificate would do.
            secure.setSSLParameters(parameters);
            secure.startHandshake();
            secure.setSoTimeout(0);
            return secure;
        } catch (IOException e) {
            plain.close();
            throw e;
        }
    }

    private static void start(Runnable work) {
        Thread thread = new Thread(work, "tls-tunnel");
        thread.setDaemon(true);
        thread.start();
    }

    /** One connection after the other: the engine may come back after an interruption. */
    private void accept() {
        while (true) {
            Socket engine;
            try {
                engine = server.accept();
            } catch (IOException e) {
                return;
            }
            start(() -> serve(engine));
        }
    }

    private void serve(Socket engine) {
        try (Socket inside = engine; Socket outside = connector.connect(host, port)) {
            inside.setTcpNoDelay(true);
            outside.setTcpNoDelay(true);
            outside.getOutputStream().write(withHost(readHeader(inside.getInputStream()), port == 443 ? host : host + ":" + port));
            outside.getOutputStream().flush();
            start(() -> pump(outside, inside));
            pump(inside, outside);
        } catch (IOException e) {
            // The engine sees the closed connection and reports it.
        }
    }

    /** Copies until one side ends, then closes both. */
    private static void pump(Socket from, Socket to) {
        byte[] buffer = new byte[8192];
        try (Socket a = from; Socket b = to) {
            InputStream in = a.getInputStream();
            OutputStream out = b.getOutputStream();
            for (int count; (count = in.read(buffer)) > 0; ) {
                out.write(buffer, 0, count);
                out.flush();
            }
        } catch (IOException e) {
            // Closed.
        }
    }

    static byte[] readHeader(InputStream in) throws IOException {
        ByteArrayOutputStream header = new ByteArrayOutputStream();
        int end = 0;
        while (end != 0x0d0a0d0a) {
            int value = in.read();
            if (value < 0 || header.size() >= MAX_HEADER) {
                throw new IOException("no request");
            }
            header.write(value);
            end = end << 8 | value;
        }
        return header.toByteArray();
    }

    /** A reverse proxy finds the server by the name in this line. */
    static byte[] withHost(byte[] header, String host) {
        String text = new String(header, StandardCharsets.ISO_8859_1);
        return text.replaceFirst("(?im)^Host:[^\r\n]*", "Host: " + host).getBytes(StandardCharsets.ISO_8859_1);
    }
}

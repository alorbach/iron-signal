package org.ironsignal.game;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.function.BooleanSupplier;
import java.util.function.LongConsumer;

/** Fetches one large file whose size is known, and goes on where the connection broke. */
final class Download {
    private static final int TRIES = 5; // In a row without a single byte.

    private Download() {
    }

    /** @param pause milliseconds before another try, a multiple of it from the second one on */
    static void load(URL url, long size, OutputStream out, LongConsumer progress, BooleanSupplier isStopped, long pause) throws IOException {
        long done = 0;
        int failures = 0;
        while (done < size) {
            long before = done;
            IOException problem = null;
            HttpURLConnection connection = (HttpURLConnection) url.openConnection();
            try {
                connection.setConnectTimeout(10_000);
                connection.setReadTimeout(15_000);
                connection.setRequestProperty("Accept-Encoding", "identity");
                if (done > 0) {
                    connection.setRequestProperty("Range", "bytes=" + done + "-");
                }
                int answer = connection.getResponseCode();
                if (answer >= 400 && answer < 500) {
                    throw new Refused("answer " + answer);
                }
                if (answer != (done > 0 ? HttpURLConnection.HTTP_PARTIAL : HttpURLConnection.HTTP_OK)) {
                    throw new IOException("answer " + answer);
                }
                if (connection.getContentLengthLong() >= 0 && connection.getContentLengthLong() != size - done) {
                    throw new Refused("another file");
                }
                InputStream in = connection.getInputStream();
                byte[] buffer = new byte[65536];
                while (done < size) {
                    if (isStopped.getAsBoolean()) {
                        throw new Refused("stopped");
                    }
                    int n;
                    try {
                        n = in.read(buffer, 0, (int) Math.min(buffer.length, size - done));
                    } catch (IOException e) {
                        problem = e;
                        break;
                    }
                    if (n < 0) {
                        break;
                    }
                    try {
                        out.write(buffer, 0, n);
                    } catch (IOException e) {
                        throw new Refused("cannot write: " + e); // No space, most likely.
                    }
                    done += n;
                    progress.accept(done);
                }
            } catch (Refused e) {
                throw e;
            } catch (IOException e) {
                problem = e;
            } finally {
                connection.disconnect();
            }
            if (done < size) {
                failures = done > before ? 0 : failures + 1;
                if (failures >= TRIES || isStopped.getAsBoolean()) {
                    throw problem != null ? problem : new IOException("incomplete: " + done + " of " + size);
                }
                try {
                    Thread.sleep(pause * Math.max(1, failures));
                } catch (InterruptedException e) {
                    throw new IOException("stopped");
                }
            }
        }
    }

    /** Another try would not help. */
    private static final class Refused extends IOException {
        Refused(String text) {
            super(text);
        }
    }
}

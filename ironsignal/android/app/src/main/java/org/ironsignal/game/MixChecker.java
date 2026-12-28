package org.ironsignal.game;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Checks Red Alert data files: name, size and MIX header structure
 * (see common/mixfile.h). Plain Java so it can be unit tested on the host.
 *
 * Plain header: int16 count, int32 dataSize, count * {int32 crc, offset, size}
 * sorted by signed crc, then the data. Extended header: int16 0, int16 flags
 * (1 = SHA-1 digest after the data, 2 = encrypted header), then as above.
 */
final class MixChecker {
    enum Status { VALID, VALID_ENCRYPTED, DAMAGED, INCOMPATIBLE }

    static final class Spec {
        final boolean required;
        final long minSize;
        final long maxSize;

        Spec(boolean required, long minSize, long maxSize) {
            this.required = required;
            this.minSize = minSize;
            this.maxSize = maxSize;
        }
    }

    private static final long MB = 1024 * 1024;

    /** Known files with generous size limits, keyed by lower-case name. */
    static final Map<String, Spec> FILES;

    static {
        Map<String, Spec> m = new LinkedHashMap<>();
        m.put("redalert.mix", new Spec(true, 10 * MB, 64 * MB));
        m.put("main.mix", new Spec(true, 100 * MB, 800 * MB));
        m.put("expand.mix", new Spec(false, 1024, 64 * MB));
        m.put("expand2.mix", new Spec(false, 1024, 64 * MB));
        m.put("hires1.mix", new Spec(false, 1024, 64 * MB));
        m.put("lores1.mix", new Spec(false, 1024, 64 * MB));
        FILES = Collections.unmodifiableMap(m);
    }

    private static final int DIGEST_LENGTH = 20;
    // RSA-wrapped Blowfish key plus at least one cipher block of header.
    private static final int MIN_ENCRYPTED = 4 + 80 + 8;

    private MixChecker() {
    }

    static boolean isKnown(String name) {
        return FILES.containsKey(name.toLowerCase(Locale.ROOT));
    }

    static Status check(String name, File file) throws IOException {
        Spec spec = FILES.get(name.toLowerCase(Locale.ROOT));
        if (spec == null) {
            return Status.INCOMPATIBLE;
        }
        Status status = checkStructure(file);
        if (status == Status.VALID || status == Status.VALID_ENCRYPTED) {
            long size = file.length();
            if (size < spec.minSize || size > spec.maxSize) {
                return Status.INCOMPATIBLE;
            }
        }
        return status;
    }

    static Status checkStructure(File file) throws IOException {
        try (RandomAccessFile in = new RandomAccessFile(file, "r")) {
            long length = in.length();
            if (length < 6) {
                return Status.DAMAGED;
            }
            boolean digest = false;
            long headerStart = 0;
            if (readShort(in) == 0) {
                int flags = readShort(in);
                if ((flags & ~3) != 0) {
                    return Status.INCOMPATIBLE;
                }
                digest = (flags & 1) != 0;
                if ((flags & 2) != 0) {
                    return length < MIN_ENCRYPTED ? Status.DAMAGED : Status.VALID_ENCRYPTED;
                }
                headerStart = 4;
            }
            if (length < headerStart + 6) {
                return Status.DAMAGED;
            }
            in.seek(headerStart);
            int count = readShort(in);
            long dataSize = readInt(in);
            if (count <= 0 || dataSize < 0) {
                return Status.DAMAGED;
            }
            long dataStart = headerStart + 6 + 12L * count;
            if (length != dataStart + dataSize + (digest ? DIGEST_LENGTH : 0)) {
                return Status.DAMAGED;
            }
            byte[] index = new byte[12 * count];
            in.readFully(index);
            long previous = Long.MIN_VALUE;
            for (int i = 0; i < count; i++) {
                int crc = le32(index, 12 * i);
                long offset = le32(index, 12 * i + 4);
                long size = le32(index, 12 * i + 8);
                // The engine searches the index binarily, so the order matters.
                if (crc < previous || offset < 0 || size < 0 || offset + size > dataSize) {
                    return Status.DAMAGED;
                }
                previous = crc;
            }
            return Status.VALID;
        }
    }

    /** Required files that are not in the folder, as lower-case names. */
    static List<String> missing(File folder) {
        List<String> result = new ArrayList<>();
        for (Map.Entry<String, Spec> e : FILES.entrySet()) {
            if (e.getValue().required && !new File(folder, e.getKey()).isFile()) {
                result.add(e.getKey());
            }
        }
        return result;
    }

    private static int readShort(RandomAccessFile in) throws IOException {
        byte[] b = new byte[2];
        in.readFully(b);
        return (short) ((b[0] & 0xff) | (b[1] & 0xff) << 8);
    }

    private static int readInt(RandomAccessFile in) throws IOException {
        byte[] b = new byte[4];
        in.readFully(b);
        return le32(b, 0);
    }

    private static int le32(byte[] b, int at) {
        return (b[at] & 0xff) | (b[at + 1] & 0xff) << 8 | (b[at + 2] & 0xff) << 16 | (b[at + 3] & 0xff) << 24;
    }
}

package org.ironsignal.game;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Copies one data file into the target folder: temporary file, check, rename.
 * An existing file is only replaced by a complete, checked one.
 */
final class FileImporter {
    enum Result { VALID, VALID_ENCRYPTED, DAMAGED, INCOMPATIBLE, NO_SPACE, CANCELLED, FAILED }

    interface Source {
        InputStream open() throws IOException;
    }

    interface Space {
        long usable(File folder);
    }

    static final long RESERVE = 16 * 1024 * 1024;

    private final File folder;
    private final Space space;
    private final AtomicBoolean cancelled;

    FileImporter(File folder, Space space, AtomicBoolean cancelled) {
        this.folder = folder;
        this.space = space;
        this.cancelled = cancelled;
    }

    /** @param size the announced size in bytes, or -1 if unknown. */
    Result importFile(String displayName, long size, Source source) {
        String name = displayName.toLowerCase(Locale.ROOT);
        if (!MixChecker.isKnown(name)) {
            return Result.INCOMPATIBLE;
        }
        if (!folder.isDirectory() && !folder.mkdirs()) {
            return Result.FAILED;
        }
        File temp = new File(folder, name + ".tmp");
        try {
            if (size > MixChecker.FILES.get(name).maxSize) {
                return Result.INCOMPATIBLE;
            }
            if (space.usable(folder) < Math.max(size, 0) + RESERVE) {
                return Result.NO_SPACE;
            }
            long total = 0;
            try (InputStream in = source.open(); FileOutputStream out = new FileOutputStream(temp)) {
                byte[] buffer = new byte[1 << 20];
                for (int n; (n = in.read(buffer)) != -1; ) {
                    if (cancelled.get()) {
                        return Result.CANCELLED;
                    }
                    out.write(buffer, 0, n);
                    total += n;
                    if (total > MixChecker.FILES.get(name).maxSize) {
                        return Result.INCOMPATIBLE;
                    }
                }
                out.getFD().sync();
            }
            if (cancelled.get()) {
                return Result.CANCELLED;
            }
            if (size >= 0 && total != size) {
                return Result.DAMAGED;
            }
            switch (MixChecker.check(name, temp)) {
                case DAMAGED:
                    return Result.DAMAGED;
                case INCOMPATIBLE:
                    return Result.INCOMPATIBLE;
                case VALID_ENCRYPTED:
                    return temp.renameTo(new File(folder, name)) ? Result.VALID_ENCRYPTED : Result.FAILED;
                default:
                    return temp.renameTo(new File(folder, name)) ? Result.VALID : Result.FAILED;
            }
        } catch (IOException | RuntimeException e) {
            // A full disk shows up as a failed write.
            return space.usable(folder) < RESERVE ? Result.NO_SPACE : Result.FAILED;
        } finally {
            // Gone already after a successful rename.
            temp.delete();
        }
    }
}

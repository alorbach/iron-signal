package org.ironsignal.game;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.concurrent.atomic.AtomicBoolean;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** All fixtures are synthetic; no original game data is used. */
public class MixCheckerTest {
    @Rule
    public TemporaryFolder temp = new TemporaryFolder();

    /** A MIX file with one entry; flags < 0 builds the plain (old) header. */
    private static byte[] mix(int flags, int dataSize) {
        int head = flags < 0 ? 0 : 4;
        int digest = flags >= 0 && (flags & 1) != 0 ? 20 : 0;
        ByteBuffer b = ByteBuffer.allocate(head + 18 + dataSize + digest).order(ByteOrder.LITTLE_ENDIAN);
        if (flags >= 0) {
            b.putShort((short) 0).putShort((short) flags);
        }
        b.putShort((short) 1).putInt(dataSize).putInt(1234).putInt(0).putInt(dataSize);
        return b.array();
    }

    private File file(byte[] content) throws IOException {
        File f = temp.newFile();
        Files.write(f.toPath(), content);
        return f;
    }

    private MixChecker.Status structure(byte[] content) throws IOException {
        return MixChecker.checkStructure(file(content));
    }

    @Test
    public void acceptsPlainExtendedAndDigestHeaders() throws IOException {
        assertEquals(MixChecker.Status.VALID, structure(mix(-1, 100)));
        assertEquals(MixChecker.Status.VALID, structure(mix(0, 100)));
        assertEquals(MixChecker.Status.VALID, structure(mix(1, 100)));
        byte[] encrypted = new byte[200];
        encrypted[2] = 2;
        assertEquals(MixChecker.Status.VALID_ENCRYPTED, structure(encrypted));
    }

    @Test
    public void reportsTruncatedAndCorruptFiles() throws IOException {
        byte[] good = mix(-1, 100);
        assertEquals(MixChecker.Status.DAMAGED, structure(new byte[0]));
        assertEquals(MixChecker.Status.DAMAGED, structure(Arrays.copyOf(good, good.length - 1)));
        assertEquals(MixChecker.Status.DAMAGED, structure(Arrays.copyOf(good, good.length + 1)));
        byte[] outOfRange = good.clone();
        outOfRange[14] = (byte) 200; // entry size larger than the data section
        assertEquals(MixChecker.Status.DAMAGED, structure(outOfRange));
        byte[] shortEncrypted = {0, 0, 2, 0, 1, 2, 3, 4};
        assertEquals(MixChecker.Status.DAMAGED, structure(shortEncrypted));
    }

    @Test
    public void rejectsUnknownFlagsNamesAndSizes() throws IOException {
        assertEquals(MixChecker.Status.INCOMPATIBLE, structure(mix(8, 10)));
        assertEquals(MixChecker.Status.INCOMPATIBLE, MixChecker.check("conquer.mix", file(mix(-1, 2000))));
        assertEquals(MixChecker.Status.INCOMPATIBLE, MixChecker.check("REDALERT.MIX", file(mix(-1, 2000))));
        assertEquals(MixChecker.Status.VALID, MixChecker.check("EXPAND.MIX", file(mix(-1, 2000))));
    }

    @Test
    public void listsMissingRequiredFiles() throws IOException {
        File folder = temp.newFolder();
        assertEquals(Arrays.asList("redalert.mix", "main.mix"), MixChecker.missing(folder));
        new File(folder, "main.mix").createNewFile();
        assertEquals(Arrays.asList("redalert.mix"), MixChecker.missing(folder));
    }

    private static FileImporter.Source bytes(byte[] content) {
        return () -> new ByteArrayInputStream(content);
    }

    @Test
    public void importsUnderLowerCaseNameViaTemporaryFile() throws IOException {
        File folder = new File(temp.getRoot(), "original");
        FileImporter importer = new FileImporter(folder, f -> Long.MAX_VALUE, new AtomicBoolean());
        byte[] content = mix(-1, 2000);
        assertEquals(FileImporter.Result.VALID, importer.importFile("EXPAND.MIX", content.length, bytes(content)));
        assertArrayEquals(content, Files.readAllBytes(new File(folder, "expand.mix").toPath()));
        assertFalse(new File(folder, "expand.mix.tmp").exists());
    }

    @Test
    public void failuresKeepTheOldFileAndLeaveNoTemporary() throws IOException {
        File folder = temp.newFolder();
        File target = new File(folder, "expand.mix");
        byte[] old = mix(-1, 3000);
        Files.write(target.toPath(), old);
        byte[] content = mix(-1, 2000);

        AtomicBoolean cancel = new AtomicBoolean();
        FileImporter importer = new FileImporter(folder, f -> Long.MAX_VALUE, cancel);
        assertEquals(FileImporter.Result.DAMAGED,
                importer.importFile("expand.mix", content.length, bytes(Arrays.copyOf(content, 500))));
        assertEquals(FileImporter.Result.FAILED, importer.importFile("expand.mix", -1, () -> new InputStream() {
            @Override
            public int read() throws IOException {
                throw new IOException("provider gone");
            }
        }));
        cancel.set(true);
        assertEquals(FileImporter.Result.CANCELLED, importer.importFile("expand.mix", -1, bytes(content)));
        FileImporter full = new FileImporter(folder, f -> 1000, new AtomicBoolean());
        assertEquals(FileImporter.Result.NO_SPACE, full.importFile("expand.mix", content.length, bytes(content)));

        assertArrayEquals(old, Files.readAllBytes(target.toPath()));
        assertFalse(new File(folder, "expand.mix.tmp").exists());
    }

    @Test
    public void installerCopiesOnceAndReplacesOnUpdate() throws IOException {
        File files = temp.newFolder();
        byte[][] data = {{1, 2, 3}};
        AssetInstaller.Source source = name -> new ByteArrayInputStream(name.equals(AssetInstaller.MANIFEST)
                ? ("a.mix " + data[0].length + " x" + data[0][0] + "\n").getBytes() : data[0]);
        AssetInstaller.install(source, files);
        File installed = new File(files, "gamedata/a.mix");
        assertArrayEquals(data[0], Files.readAllBytes(installed.toPath()));
        File stale = new File(files, "gamedata/stale.mix");
        stale.createNewFile();
        AssetInstaller.install(source, files);
        assertEquals(true, stale.exists());
        data[0] = new byte[] {9, 9};
        AssetInstaller.install(source, files);
        assertArrayEquals(data[0], Files.readAllBytes(installed.toPath()));
        assertFalse(stale.exists());
    }
}

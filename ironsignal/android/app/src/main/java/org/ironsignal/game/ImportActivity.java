package org.ironsignal.game;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicBoolean;

/** Lets the player copy their own data files through the Storage Access Framework. */
public class ImportActivity extends Activity {
    private static final int PICK_FOLDER = 1;
    private static final int PICK_FILES = 2;

    private static final class Item {
        final Uri uri;
        final String name;
        final long size;

        Item(Uri uri, String name, long size) {
            this.uri = uri;
            this.name = name;
            this.size = size;
        }
    }

    private final AtomicBoolean cancelled = new AtomicBoolean();
    private Button folderButton;
    private Button filesButton;
    private Button cancelButton;
    private ProgressBar progress;
    private TextView report;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        int pad = (int) (24 * getResources().getDisplayMetrics().density);
        column.setPadding(pad, pad, pad, pad);

        TextView intro = new TextView(this);
        intro.setText(R.string.import_intro);
        column.addView(intro);
        folderButton = button(column, R.string.pick_folder,
                v -> startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_FOLDER));
        filesButton = button(column, R.string.pick_files, v -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(intent, PICK_FILES);
        });
        cancelButton = button(column, R.string.cancel, v -> cancelled.set(true));
        cancelButton.setVisibility(View.GONE);
        progress = new ProgressBar(this);
        progress.setVisibility(View.GONE);
        column.addView(progress);
        report = new TextView(this);
        report.setTextIsSelectable(true);
        column.addView(report);

        ScrollView scroll = new ScrollView(this);
        scroll.setFitsSystemWindows(true);
        scroll.addView(column);
        setContentView(scroll);
    }

    private Button button(LinearLayout parent, int text, View.OnClickListener listener) {
        Button b = new Button(this);
        b.setText(text);
        b.setOnClickListener(listener);
        parent.addView(b);
        return b;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (resultCode != RESULT_OK || data == null) {
            return;
        }
        final Uri tree = requestCode == PICK_FOLDER ? data.getData() : null;
        final List<Uri> files = new ArrayList<>();
        if (requestCode == PICK_FILES) {
            if (data.getClipData() != null) {
                for (int i = 0; i < data.getClipData().getItemCount(); i++) {
                    files.add(data.getClipData().getItemAt(i).getUri());
                }
            } else if (data.getData() != null) {
                files.add(data.getData());
            }
        }
        cancelled.set(false);
        setBusy(true);
        report.setText("");
        new Thread(() -> run(tree, files), "import").start();
    }

    private void run(Uri tree, List<Uri> files) {
        File folder = new File(getFilesDir(), "original");
        try {
            List<Item> items = new ArrayList<>();
            if (tree != null) {
                Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(
                        tree, DocumentsContract.getTreeDocumentId(tree));
                String[] columns = {DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                        DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_SIZE};
                try (Cursor c = getContentResolver().query(children, columns, null, null, null)) {
                    while (c != null && c.moveToNext()) {
                        String name = c.getString(1);
                        if (name != null && MixChecker.isKnown(name)) {
                            items.add(new Item(DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(0)),
                                    name, c.isNull(2) ? -1 : c.getLong(2)));
                        }
                    }
                }
                if (items.isEmpty()) {
                    line(getString(R.string.nothing_found));
                }
            } else {
                String[] columns = {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
                for (Uri uri : files) {
                    try (Cursor c = getContentResolver().query(uri, columns, null, null, null)) {
                        if (c != null && c.moveToFirst() && c.getString(0) != null) {
                            items.add(new Item(uri, c.getString(0), c.isNull(1) ? -1 : c.getLong(1)));
                        } else {
                            line(getString(R.string.read_failed));
                        }
                    }
                }
            }

            FileImporter importer = new FileImporter(folder, File::getUsableSpace, cancelled);
            for (Item item : items) {
                if (cancelled.get()) {
                    break;
                }
                String shown = item.name.toUpperCase(Locale.ROOT);
                line(getString(R.string.copying, shown));
                FileImporter.Result result = importer.importFile(item.name, item.size,
                        () -> getContentResolver().openInputStream(item.uri));
                int message = message(result);
                if (message != 0) {
                    line(getString(message, shown));
                }
            }
            if (cancelled.get()) {
                line(getString(R.string.cancelled));
            }
        } catch (RuntimeException e) {
            line(getString(R.string.read_failed));
        }

        List<String> missing = MixChecker.missing(folder);
        for (String name : missing) {
            line(getString(R.string.status_missing, name.toUpperCase(Locale.ROOT)));
        }
        if (missing.isEmpty()) {
            line(getString(R.string.all_present));
        }
        runOnUiThread(() -> setBusy(false));
    }

    private static int message(FileImporter.Result result) {
        switch (result) {
            case VALID:
                return R.string.status_valid;
            case VALID_ENCRYPTED:
                return R.string.status_valid_encrypted;
            case DAMAGED:
                return R.string.status_damaged;
            case INCOMPATIBLE:
                return R.string.status_incompatible;
            case NO_SPACE:
                return R.string.status_no_space;
            case FAILED:
                return R.string.status_failed;
            default:
                return 0;
        }
    }

    private void line(String text) {
        runOnUiThread(() -> report.append(text + "\n"));
    }

    private void setBusy(boolean busy) {
        folderButton.setEnabled(!busy);
        filesButton.setEnabled(!busy);
        cancelButton.setVisibility(busy ? View.VISIBLE : View.GONE);
        progress.setVisibility(busy ? View.VISIBLE : View.GONE);
        if (busy) {
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        } else {
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        }
    }

    @Override
    protected void onDestroy() {
        cancelled.set(true);
        super.onDestroy();
    }
}

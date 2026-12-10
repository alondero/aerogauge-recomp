package io.github.alondero.aerogaugerecomp;

import android.animation.ObjectAnimator;
import android.animation.ValueAnimator;
import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.net.Uri;
import android.os.*;
import android.view.*;
import android.view.animation.AccelerateDecelerateInterpolator;
import android.widget.*;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;

/**
 * First screen of the app. A rail holds the art, the ROM state and the one main
 * action (Import ROM until a ROM is stored, Play afterwards); a list holds the
 * optional setup. Wide windows show them side by side, narrow ones stacked.
 */
public final class LauncherActivity extends Activity {
    private static final int BLUETOOTH = 5;
    private static final ExecutorService WORK = Executors.newSingleThreadExecutor();
    private static volatile boolean busy;
    private static volatile String message = "";
    private static volatile LauncherActivity current;
    private LauncherUi ui;
    private LinearLayout rail, list;
    private ImageView logo;
    private ObjectAnimator hover;
    private TextView romState, status, touchSummary;
    private ProgressBar progress;
    private Button play, importRom;
    private final Button[] touchChoices = new Button[TouchMode.MODES.length];
    private LauncherUi.Row backup, restore, driver, systemDriver, diagnostics, reimport;
    private boolean resumed;
    private boolean pendingPlay;
    private int insetLeft, insetTop, insetRight, insetBottom;

    private boolean supportsJapan() {
        // The packager includes this table only when the native library has
        // Japanese generated code. Reject unsupported imports before replacing
        // the installed ROM, including in locally built USA-only APKs.
        try (InputStream ignored = getAssets().open("aerogauge.jp.syms.toml")) {
            return true;
        } catch (IOException absent) { return false; }
    }

    private boolean hasRom() { return new File(getFilesDir(), RomImport.NAME).isFile(); }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        drawBehindSystemBars();
        ui = new LauncherUi(this);
        buildRail();
        buildList();
        arrange();
        refresh();
        (hasRom() ? play : importRom).requestFocus();
    }

    @Override public void onConfigurationChanged(Configuration configuration) {
        super.onConfigurationChanged(configuration);
        arrange();
    }

    // Android 15 always draws under the system bars. Ask for the same on older
    // versions, so pad() is the only place that keeps content clear of them.
    @SuppressWarnings("deprecation")
    private void drawBehindSystemBars() {
        if (Build.VERSION.SDK_INT >= 30) getWindow().setDecorFitsSystemWindows(false);
        else getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    private void buildRail() {
        rail = new LinearLayout(this);
        rail.setOrientation(LinearLayout.VERTICAL);
        rail.setGravity(Gravity.CENTER_HORIZONTAL);

        logo = new ImageView(this);
        logo.setImageResource(R.drawable.launcher_logo);
        logo.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        rail.addView(logo);
        if (ValueAnimator.areAnimatorsEnabled()) {
            hover = ObjectAnimator.ofFloat(logo, View.TRANSLATION_Y, -ui.dp(3), ui.dp(3));
            hover.setDuration(2400);
            hover.setRepeatCount(ValueAnimator.INFINITE);
            hover.setRepeatMode(ValueAnimator.REVERSE);
            hover.setInterpolator(new AccelerateDecelerateInterpolator());
        }

        romState = ui.eyebrow("", LauncherUi.ACCENT);
        romState.setGravity(Gravity.CENTER_HORIZONTAL);
        romState.setPadding(0, ui.dp(16), 0, 0);
        rail.addView(romState, fullWidth());

        status = ui.text("", 15, LauncherUi.INK, false);
        status.setGravity(Gravity.CENTER_HORIZONTAL);
        status.setPadding(0, ui.dp(8), 0, 0);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        rail.addView(status, fullWidth());

        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setIndeterminate(true);
        progress.setIndeterminateTintList(ColorStateList.valueOf(LauncherUi.ACCENT));
        progress.setVisibility(View.INVISIBLE);
        rail.addView(progress, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, ui.dp(20)));

        importRom = ui.primaryButton("Import ROM");
        importRom.setOnClickListener(v -> choose(PickerResults.IMPORT_ROM));
        rail.addView(importRom, fullWidth());
        play = ui.primaryButton("Play");
        play.setOnClickListener(v -> prepareGame());
        rail.addView(play, fullWidth());
    }

    private void buildList() {
        list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);

        list.addView(ui.sectionHeading("Controls"));
        LinearLayout touch = new LinearLayout(this);
        touch.setOrientation(LinearLayout.VERTICAL);
        touch.setPadding(ui.dp(20), ui.dp(6), ui.dp(20), ui.dp(16));
        touch.addView(ui.text("Touch controls", 17, LauncherUi.INK, true));
        LinearLayout choices = ui.choiceGroup();
        for (int i = 0; i < touchChoices.length; i++) {
            final int mode = TouchMode.MODES[i];
            touchChoices[i] = ui.choiceButton(TouchMode.name(mode));
            touchChoices[i].setContentDescription("Touch controls: " + TouchMode.name(mode));
            touchChoices[i].setOnClickListener(v -> {
                getSharedPreferences(TouchMode.STORE, MODE_PRIVATE).edit().putInt(TouchMode.KEY, mode).apply();
                showTouchControls();
            });
            choices.addView(touchChoices[i], new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        }
        LinearLayout.LayoutParams choicesPlace = fullWidth();
        choicesPlace.topMargin = ui.dp(10);
        touch.addView(choices, choicesPlace);
        touchSummary = ui.text("", 14, LauncherUi.MUTED, false);
        touchSummary.setPadding(0, ui.dp(10), 0, 0);
        touchSummary.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        touch.addView(touchSummary);
        TextView layout = ui.text("Steer with the left stick. Hold A to accelerate, B to brake and Z to drift. "
            + "Start pauses the game.", 14, LauncherUi.MUTED, false);
        layout.setPadding(0, ui.dp(10), 0, 0);
        touch.addView(layout);
        TextView gamepads = ui.text("Bluetooth and USB gamepads work without setup.", 14, LauncherUi.MUTED, false);
        gamepads.setPadding(0, ui.dp(4), 0, 0);
        touch.addView(gamepads);
        list.addView(touch);
        list.addView(ui.divider());

        list.addView(ui.sectionHeading("Saves"));
        backup = ui.row("Back up saves", "Export your saves as a ZIP. Keep it somewhere other than this device.");
        backup.setOnClickListener(v -> create(PickerResults.EXPORT_SAVES, "application/zip", "AeroGauge-saves.zip"));
        addRow(backup);
        restore = ui.row("Restore saves", "Replace the current saves with a backup ZIP.");
        restore.setOnClickListener(v -> choose(PickerResults.RESTORE_SAVES));
        addRow(restore);

        list.addView(ui.sectionHeading("If something goes wrong"));
        driver = ui.row("Import GPU driver ZIP", "");
        driver.setOnClickListener(v -> choose(PickerResults.IMPORT_DRIVER));
        addRow(driver);
        systemDriver = ui.row("Use system GPU driver", "Go back to the driver that came with this device.");
        systemDriver.setOnClickListener(v -> work(() -> {
            DriverImport.useSystem(this);
            return "Using the system GPU driver.";
        }));
        addRow(systemDriver);
        diagnostics = ui.row("Export diagnostics", "Save the game log to attach to a bug report. It holds no ROM or saves.");
        diagnostics.setOnClickListener(v -> create(PickerResults.EXPORT_DIAGNOSTICS, "text/plain", "AeroGauge-diagnostics.txt"));
        addRow(diagnostics);
        reimport = ui.row("Import ROM again", "Replace the stored game file with a new copy of your cartridge dump.");
        reimport.setOnClickListener(v -> choose(PickerResults.IMPORT_ROM));
        addRow(reimport);

        String version = "";
        try { version = "Version " + getPackageManager().getPackageInfo(getPackageName(), 0).versionName + ". "; }
        catch (Exception ignored) { }
        TextView storage = ui.text(version + "Saves and settings stay in this app’s storage and survive updates. "
            + "Uninstalling or clearing app data removes them. Graphics and enhancements are in Menu while playing.",
            13, LauncherUi.MUTED, false);
        storage.setPadding(ui.dp(20), ui.dp(24), ui.dp(20), 0);
        list.addView(storage);
        TextView credit = ui.eyebrow("Fan art by Gary (POOTERMAN)", LauncherUi.MUTED);
        credit.setPadding(ui.dp(20), ui.dp(12), ui.dp(20), ui.dp(28));
        list.addView(credit);
    }

    private void addRow(LauncherUi.Row row) {
        View divider = ui.divider();
        row.setTag(divider);
        list.addView(row);
        list.addView(divider);
    }

    private static void showRow(LauncherUi.Row row, boolean shown) {
        int visibility = shown ? View.VISIBLE : View.GONE;
        row.setVisibility(visibility);
        ((View) row.getTag()).setVisibility(visibility);
    }

    private LinearLayout.LayoutParams fullWidth() {
        return new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
    }

    private static void detach(View view) {
        if (view.getParent() instanceof ViewGroup) ((ViewGroup) view.getParent()).removeView(view);
    }

    private ScrollView scrolling(View content) {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.addView(content);
        return scroll;
    }

    private void arrange() {
        Configuration configuration = getResources().getConfiguration();
        int width = configuration.screenWidthDp, height = configuration.screenHeightDp;
        boolean wide = width >= 600 && width > height || width >= 840;
        View focused = getCurrentFocus();
        detach(rail);
        detach(list);

        int art = wide ? Math.max(120, Math.min(260, Math.round(height * 0.48f))) : 216;
        logo.setLayoutParams(new LinearLayout.LayoutParams(ui.dp(art), ui.dp(art)));
        rail.setBackground(ui.railBackground(ui.dp(art * 1.2f)));
        rail.setGravity(wide ? Gravity.CENTER : Gravity.CENTER_HORIZONTAL);

        View content;
        if (wide) {
            LinearLayout panes = new LinearLayout(this);
            panes.setOrientation(LinearLayout.HORIZONTAL);
            int railWidth = Math.min(420, Math.round(width * 0.42f));
            panes.addView(scrolling(rail), new LinearLayout.LayoutParams(ui.dp(railWidth), LinearLayout.LayoutParams.MATCH_PARENT));
            View edge = new View(this);
            edge.setBackgroundColor(LauncherUi.LINE);
            panes.addView(edge, new LinearLayout.LayoutParams(Math.max(1, ui.dp(1)), LinearLayout.LayoutParams.MATCH_PARENT));
            panes.addView(scrolling(list), new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1));
            content = panes;
        } else {
            LinearLayout column = new LinearLayout(this);
            column.setOrientation(LinearLayout.VERTICAL);
            column.addView(rail, fullWidth());
            column.addView(ui.divider());
            column.addView(list, fullWidth());
            content = scrolling(column);
        }
        content.setBackgroundColor(LauncherUi.GROUND);
        content.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets bars = insets.getInsets(
                    WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                insetLeft = bars.left; insetTop = bars.top; insetRight = bars.right; insetBottom = bars.bottom;
            } else {
                insetLeft = insets.getSystemWindowInsetLeft(); insetTop = insets.getSystemWindowInsetTop();
                insetRight = insets.getSystemWindowInsetRight(); insetBottom = insets.getSystemWindowInsetBottom();
            }
            pad(wide);
            return insets;
        });
        pad(wide);
        setContentView(content);
        if (focused != null) focused.requestFocus();
    }

    private void pad(boolean wide) {
        int edge = ui.dp(24);
        if (wide) {
            rail.setPadding(edge + insetLeft, edge + insetTop, edge, edge + insetBottom);
            list.setPadding(0, insetTop, insetRight, insetBottom);
        } else {
            rail.setPadding(edge + insetLeft, edge + insetTop, edge + insetRight, edge);
            list.setPadding(insetLeft, 0, insetRight, insetBottom);
        }
    }

    @Override protected void onResume() {
        super.onResume(); resumed = true;
        current = this;
        File error = new File(getFilesDir(), "startup-error.txt");
        if (error.isFile()) {
            try {
                message = new String(Files.readAllBytes(error.toPath()), StandardCharsets.UTF_8);
                error.delete();
            } catch (IOException ignored) { }
        }
        if (hover != null) { if (hover.isStarted()) hover.resume(); else hover.start(); }
        refresh();
    }

    @Override protected void onPause() {
        resumed = false;
        if (current == this) current = null;
        if (hover != null) hover.pause();
        super.onPause();
    }

    private void refresh() {
        boolean rom = hasRom();
        romState.setText(rom ? "ROM verified" : "Add your game to start");
        romState.setTextColor(rom ? LauncherUi.READY : LauncherUi.ACCENT);
        status.setText(!message.isEmpty() ? message : rom
            ? "Your game is ready. See you on the starting grid."
            : "This app does not include the game. Choose your own "
                + (supportsJapan() ? "USA or Japan Rev A" : "USA")
                + " cartridge dump (.z64, .v64 or .n64). It is checked and copied into this app.");
        progress.setVisibility(busy ? View.VISIBLE : View.INVISIBLE);
        importRom.setVisibility(rom ? View.GONE : View.VISIBLE);
        play.setVisibility(rom ? View.VISIBLE : View.GONE);
        showRow(reimport, rom);
        importRom.setEnabled(!busy);
        play.setEnabled(rom && !busy);
        for (Button choice : touchChoices) {
            choice.setEnabled(!busy);
            choice.setAlpha(busy ? LauncherUi.DISABLED : 1f);
        }
        for (LauncherUi.Row row : new LauncherUi.Row[]{backup, restore, driver, systemDriver, diagnostics, reimport})
            row.setEnabled(!busy);
        driver.detail.setText("In use: " + DriverImport.description(this)
            + ". If graphics fail to start or look wrong on an Adreno GPU, import a Mesa Turnip driver you trust.");
        showRow(systemDriver, DriverImport.imported(this));
        showTouchControls();
    }

    private void showTouchControls() {
        int mode = TouchMode.normalize(getSharedPreferences(TouchMode.STORE, MODE_PRIVATE).getInt(TouchMode.KEY, TouchMode.AUTO));
        for (int i = 0; i < touchChoices.length; i++) touchChoices[i].setSelected(TouchMode.MODES[i] == mode);
        touchSummary.setText(TouchMode.summary(mode));
    }

    private void choose(int request) {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), request);
    }

    private void create(int request, String type, String name) {
        startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
            .setType(type).putExtra(Intent.EXTRA_TITLE, name), request);
    }

    interface Operation { String run() throws Exception; }

    private void work(Operation operation) {
        if (busy) return;
        busy = true; message = "Working…"; refresh();
        WORK.execute(() -> {
            try { message = operation.run(); }
            catch (Exception error) { message = error.getMessage() == null ? "Could not complete the operation. Please try again." : error.getMessage(); }
            finally { busy = false; }
            LauncherActivity activity = current;
            if (activity != null) activity.runOnUiThread(() -> {
                if (!activity.isFinishing() && !activity.isDestroyed()) activity.refresh();
            });
        });
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        PickerResults.deliver(request, result == RESULT_OK, data == null ? null : data.getData(),
            new PickerResults.Actions<Uri>() {
                @Override public void importRom(Uri file) { LauncherActivity.this.importRom(file); }
                @Override public void importDriver(Uri file) { work(() -> "GPU driver ready: " + DriverImport.install(LauncherActivity.this, file)); }
                @Override public void exportSaves(Uri destination) { LauncherActivity.this.exportSaves(destination); }
                @Override public void restoreSaves(Uri file) { LauncherActivity.this.restoreSaves(file); }
                @Override public void exportDiagnostics(Uri destination) { LauncherActivity.this.exportDiagnostics(destination); }
            });
    }

    private void importRom(Uri uri) {
        work(() -> {
            try (InputStream input = getContentResolver().openInputStream(uri)) { RomImport.install(input, getFilesDir(), supportsJapan()); }
            return "ROM verified. Ready to race!";
        });
    }

    private void exportSaves(Uri uri) {
        work(() -> {
            // The launcher only exports once the game process releases its driver lock.
            try (AutoCloseable lock = DriverImport.storageLock(this);
                 OutputStream output = getContentResolver().openOutputStream(uri, "wt")) {
                if (output == null) throw new IOException("Cannot write to the selected location.");
                SaveTransfer.export(this, output);
            }
            return "Save backup exported. Keep it somewhere safe.";
        });
    }

    private void restoreSaves(Uri uri) {
        new AlertDialog.Builder(this).setTitle("Restore saves?")
            .setMessage("This replaces the current AeroGauge EEPROM and Controller Pak files. Continue only if this backup is yours.")
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Restore", (dialog, which) -> work(() -> {
                try (InputStream input = getContentResolver().openInputStream(uri);
                     AutoCloseable lock = DriverImport.storageLock(this)) {
                    SaveTransfer.restore(this, input);
                }
                return "Saves restored. Launch the game to continue.";
            })).show();
    }

    private void exportDiagnostics(Uri uri) {
        work(() -> {
            File log = new File(getFilesDir(), "native.log");
            if (!log.isFile()) return "No game diagnostics yet. Launch the game first.";
            try (OutputStream out = getContentResolver().openOutputStream(uri, "wt")) {
                if (out == null) throw new IOException("Cannot write to the selected location.");
                Files.copy(log.toPath(), out);
            }
            return "Diagnostics exported.";
        });
    }

    private void prepareGame() {
        if (Build.VERSION.SDK_INT >= 31 && checkSelfPermission(android.Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
            pendingPlay = true;
            requestPermissions(new String[]{android.Manifest.permission.BLUETOOTH_CONNECT, android.Manifest.permission.BLUETOOTH_SCAN}, BLUETOOTH);
            return;
        }
        prepareGameAfterPermissions();
    }

    @Override public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        if (request == BLUETOOTH && pendingPlay) {
            pendingPlay = false;
            prepareGameAfterPermissions();
        }
    }

    private void prepareGameAfterPermissions() {
        work(() -> {
            copyGameAssetsIfNeeded();
            LauncherActivity activity = current;
            if (activity != null) activity.runOnUiThread(() -> {
                if (activity.resumed && !activity.isFinishing() && !activity.isDestroyed())
                    activity.startActivity(new Intent(activity, GameActivity.class));
            });
            return "Your game is ready.";
        });
    }

    private void copyGameAssetsIfNeeded() throws Exception {
        long packageStamp = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
        SharedPreferences preferences = getSharedPreferences("player", 0);
        File symbols = new File(getFilesDir(), "aerogauge.syms.toml");
        File assets = new File(getFilesDir(), "assets");
        if (preferences.getLong("assets_stamp", 0) == packageStamp && assets.isDirectory() && symbols.isFile()) return;
        copyAsset("assets");
        copyAsset("aerogauge.syms.toml");
        preferences.edit().putLong("assets_stamp", packageStamp).apply();
    }

    private void copyAsset(String path) throws Exception {
        String[] children = getAssets().list(path);
        File destination = new File(getFilesDir(), path);
        if (children != null && children.length > 0) {
            if (!destination.isDirectory() && !destination.mkdirs()) throw new IOException("Cannot prepare game files.");
            for (String child : children) copyAsset(path + "/" + child);
        } else {
            try (InputStream input = getAssets().open(path)) { Files.copy(input, destination.toPath(), StandardCopyOption.REPLACE_EXISTING); }
        }
    }
}

package io.github.alondero.aerogaugerecomp;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;

final class Uri {
    final File file;
    Uri(File file) { this.file = file; }
}

class Intent {
    private final Uri data;
    Intent(Uri data) { this.data = data; }
    Uri getData() { return data; }
}

class View {
    static final int VISIBLE = 0, INVISIBLE = 4, GONE = 8;
    interface OnClickListener { void onClick(View view); }
    int visibility = VISIBLE;
    boolean selected;
    Object tag;
    OnClickListener click;
    void setVisibility(int value) { visibility = value; }
    void setTag(Object value) { tag = value; }
    Object getTag() { return tag; }
    void setEnabled(boolean value) { }
    void setAlpha(float value) { }
    void setSelected(boolean value) { selected = value; }
    void setText(CharSequence value) { }
    void setTextColor(int value) { }
    void setOnClickListener(OnClickListener listener) { click = listener; }
}

class Button extends View { }

class LinearLayout extends View {
    final List<View> children = new ArrayList<>();
    void addView(View view) { children.add(view); }
}

class LauncherUi {
    static final int READY = 1, ACCENT = 2;
    static final float DISABLED = 0.4f;
    static final class Row extends View { final View detail = new View(); }
    View divider() { return new View(); }
}

final class Preferences {
    private final Map<String, Integer> values = new HashMap<>();
    int getInt(String key, int fallback) { return values.getOrDefault(key, fallback); }
    Preferences edit() { return this; }
    Preferences putInt(String key, int value) { values.put(key, value); return this; }
    void apply() { }
}

class Activity {
    static final int RESULT_OK = -1, RESULT_CANCELED = 0, MODE_PRIVATE = 0;
    static final Map<String, Preferences> STORES = new HashMap<>();
    static File files;
    Preferences getSharedPreferences(String name, int mode) { return STORES.computeIfAbsent(name, key -> new Preferences()); }
    File getFilesDir() { return files; }
    Activity getContentResolver() { return this; }
    InputStream openInputStream(Uri uri) throws IOException { return new FileInputStream(uri.file); }
    OutputStream openOutputStream(Uri uri, String mode) throws IOException { return new FileOutputStream(uri.file); }
    void onActivityResult(int request, int result, Intent data) { }
    void runOnUiThread(Runnable action) { action.run(); }
    boolean isFinishing() { return false; }
    boolean isDestroyed() { return false; }
}

final class AlertDialog {
    interface Choice { void onClick(AlertDialog dialog, int which); }
    static AlertDialog shown;
    Choice accept;
    static final class Builder {
        private final AlertDialog dialog = new AlertDialog();
        Builder(Activity activity) { }
        Builder setTitle(String text) { return this; }
        Builder setMessage(String text) { return this; }
        Builder setNegativeButton(String text, Choice choice) { return this; }
        Builder setPositiveButton(String text, Choice choice) { dialog.accept = choice; return this; }
        AlertDialog show() { return shown = dialog; }
    }
}

final class RomImport {
    static final String NAME = "game.z64";
    static void install(InputStream input, File directory, boolean japan) throws IOException {
        LauncherActivityTest.record("rom", input);
    }
}

final class DriverImport {
    static boolean imported;
    static boolean imported(Activity activity) { return imported; }
    static String description(Activity activity) { return "driver"; }
    static AutoCloseable storageLock(Activity activity) { return () -> { }; }
    static String install(Activity activity, Uri file) throws IOException {
        LauncherActivityTest.record("driver", new FileInputStream(file.file));
        return "driver";
    }
}

final class SaveTransfer {
    static void export(Activity activity, OutputStream output) throws IOException { output.write("saves".getBytes(StandardCharsets.UTF_8)); }
    static void restore(Activity activity, InputStream input) throws IOException { LauncherActivityTest.record("restore", input); }
}

final class LauncherActivity extends Activity {
    static final ExecutorService WORK = Executors.newSingleThreadExecutor();
    static volatile boolean busy;
    static volatile String message = "";
    static volatile LauncherActivity current;
    final LauncherUi ui = new LauncherUi();
    final LinearLayout list = new LinearLayout();
    final View romState = new View(), status = new View(), touchSummary = new View(), progress = new View();
    final Button play = new Button(), importRom = new Button();
    final Button[] touchChoices = new Button[TouchMode.MODES.length];
    final LauncherUi.Row backup = new LauncherUi.Row(), restore = new LauncherUi.Row(), driver = new LauncherUi.Row(),
        systemDriver = new LauncherUi.Row(), diagnostics = new LauncherUi.Row(), reimport = new LauncherUi.Row();
    interface Operation { String run() throws Exception; }
    boolean supportsJapan() { return true; }
    void update() { refresh(); }

    LauncherActivity() {
        for (LauncherUi.Row row : rows()) addRow(row);
        for (int i = 0; i < touchChoices.length; i++) {
            final int mode = TouchMode.MODES[i];
            touchChoices[i] = new Button();
            @TOUCH_CHOICE@
        }
    }

    LauncherUi.Row[] rows() { return new LauncherUi.Row[]{backup, restore, driver, systemDriver, diagnostics, reimport}; }

    @LAUNCHER_METHODS@
}

final class TouchControls {
    final int mode;
    boolean hidden;
    TouchControls(Activity activity, int mode) { this.mode = mode; }
    void release() { }
    void invalidate() { }

    @TOUCH_METHODS@
}

final class GameActivity extends Activity {
    TouchControls open() { return new TouchControls(@GAME_TOUCH_ARGUMENTS@); }
}

public final class LauncherActivityTest {
    private static final List<String> events = Collections.synchronizedList(new ArrayList<>());

    static void record(String action, InputStream input) throws IOException {
        try (input) { events.add(action + " " + new String(input.readAllBytes(), StandardCharsets.UTF_8)); }
    }

    private static void check(boolean condition, String message) {
        if (!condition) throw new AssertionError(message + "; events " + events);
    }

    private static void settle() throws Exception {
        LauncherActivity.WORK.submit(() -> { }).get(10, TimeUnit.SECONDS);
    }

    private static Uri document(String content) throws IOException {
        File file = File.createTempFile("picked", null, Activity.files);
        Files.writeString(file.toPath(), content);
        return new Uri(file);
    }

    private static void pick(LauncherActivity launcher, int request, Uri uri) throws Exception {
        launcher.onActivityResult(request, Activity.RESULT_OK, new Intent(uri));
        settle();
    }

    private static void results(LauncherActivity launcher) throws Exception {
        pick(launcher, PickerResults.IMPORT_ROM, document("rom bytes"));
        check(events.equals(List.of("rom rom bytes")), "the picked ROM was not imported");
        events.clear();
        pick(launcher, PickerResults.IMPORT_DRIVER, document("driver bytes"));
        check(events.equals(List.of("driver driver bytes")), "the picked driver was not installed");
        events.clear();

        Uri backup = document("");
        pick(launcher, PickerResults.EXPORT_SAVES, backup);
        check(Files.readString(backup.file.toPath()).equals("saves"), "the save backup was not written");
        Files.writeString(new File(Activity.files, "native.log").toPath(), "log");
        Uri diagnostics = document("");
        pick(launcher, PickerResults.EXPORT_DIAGNOSTICS, diagnostics);
        check(Files.readString(diagnostics.file.toPath()).equals("log"), "the diagnostics were not written");

        launcher.onActivityResult(PickerResults.IMPORT_ROM, Activity.RESULT_CANCELED, new Intent(document("cancelled")));
        launcher.onActivityResult(PickerResults.IMPORT_ROM, Activity.RESULT_OK, null);
        settle();
        check(events.isEmpty(), "a cancelled picker still ran its action");
    }

    private static void restore(LauncherActivity launcher) throws Exception {
        AlertDialog.shown = null;
        pick(launcher, PickerResults.RESTORE_SAVES, document("backup"));
        check(AlertDialog.shown != null, "restoring did not ask for confirmation");
        check(events.isEmpty(), "saves were replaced before the user confirmed");
        AlertDialog.shown.accept.onClick(AlertDialog.shown, 0);
        settle();
        check(events.equals(List.of("restore backup")), "confirming did not restore the picked backup");
        events.clear();
    }

    private static void rows(LauncherActivity launcher) throws Exception {
        File rom = new File(Activity.files, RomImport.NAME);
        for (boolean hasRom : new boolean[]{false, true, false}) {
            if (hasRom) Files.writeString(rom.toPath(), "rom"); else Files.deleteIfExists(rom.toPath());
            for (boolean imported : new boolean[]{false, true, false}) {
                DriverImport.imported = imported;
                launcher.update();
                for (LauncherUi.Row row : launcher.rows()) {
                    boolean shown = row == launcher.reimport ? hasRom : row != launcher.systemDriver || imported;
                    int index = launcher.list.children.indexOf(row);
                    check(index >= 0, "a row was not added to the list");
                    check((row.visibility == View.VISIBLE) == shown, "a row has the wrong visibility");
                    check(launcher.list.children.get(index + 1).visibility == row.visibility, "a divider did not follow its row");
                }
            }
        }
    }

    private static void touch(LauncherActivity launcher) {
        for (int i = 0; i < TouchMode.MODES.length; i++) {
            launcher.touchChoices[i].click.onClick(launcher.touchChoices[i]);
            for (int other = 0; other < TouchMode.MODES.length; other++)
                check(launcher.touchChoices[other].selected == (other == i), "the launcher shows the wrong touch choice");
            TouchControls controls = new GameActivity().open();
            check(controls.mode == TouchMode.MODES[i], "the game does not read the launcher's touch setting");
            controls.setControllerConnected(true);
            check(controls.hidden == (TouchMode.MODES[i] != TouchMode.ALWAYS), "a gamepad hides the wrong touch controls");
        }
    }

    public static void main(String[] args) throws Exception {
        Activity.files = new File(args[0]);
        LauncherActivity launcher = new LauncherActivity();
        LauncherActivity.current = launcher;
        try {
            results(launcher);
            restore(launcher);
            rows(launcher);
            touch(launcher);
        } finally {
            LauncherActivity.WORK.shutdownNow();
        }
        System.out.println("OK");
    }
}

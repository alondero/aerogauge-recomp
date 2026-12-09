package io.github.alondero.aerogaugerecomp;

import java.util.ArrayList;
import java.util.List;

public final class PickerResultsTest {
    private static final List<String> calls = new ArrayList<>();
    private static final PickerResults.Actions<String> ACTIONS = new PickerResults.Actions<String>() {
        public void importRom(String file) { calls.add("rom:" + file); }
        public void importDriver(String file) { calls.add("driver:" + file); }
        public void exportSaves(String destination) { calls.add("backup:" + destination); }
        public void restoreSaves(String file) { calls.add("restore:" + file); }
        public void exportDiagnostics(String destination) { calls.add("diagnostics:" + destination); }
    };

    private static void check(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }

    private static void routes(int request, String expected) {
        calls.clear();
        check(PickerResults.deliver(request, true, "doc", ACTIONS), expected + " result is delivered");
        check(calls.size() == 1 && calls.get(0).equals(expected + ":doc"), expected + " reaches only its action, got " + calls);
        calls.clear();
        check(!PickerResults.deliver(request, false, "doc", ACTIONS) && calls.isEmpty(), expected + " ignores a cancelled picker");
        check(!PickerResults.deliver(request, true, null, ACTIONS) && calls.isEmpty(), expected + " ignores a result without a document");
    }

    public static void main(String[] args) {
        routes(PickerResults.IMPORT_ROM, "rom");
        routes(PickerResults.IMPORT_DRIVER, "driver");
        routes(PickerResults.EXPORT_SAVES, "backup");
        routes(PickerResults.RESTORE_SAVES, "restore");
        routes(PickerResults.EXPORT_DIAGNOSTICS, "diagnostics");
        calls.clear();
        check(!PickerResults.deliver(99, true, "doc", ACTIONS) && calls.isEmpty(), "unknown request is ignored");
        System.out.println("OK");
    }
}

package io.github.alondero.aerogaugerecomp;

final class PickerResults {
    static final int IMPORT_ROM = 1, IMPORT_DRIVER = 2, EXPORT_SAVES = 3, EXPORT_DIAGNOSTICS = 4, RESTORE_SAVES = 6;

    interface Actions<F> {
        void importRom(F file);
        void importDriver(F file);
        void exportSaves(F destination);
        void restoreSaves(F file);
        void exportDiagnostics(F destination);
    }

    private PickerResults() {}

    static <F> boolean deliver(int request, boolean accepted, F file, Actions<F> actions) {
        if (!accepted || file == null) return false;
        switch (request) {
            case IMPORT_ROM: actions.importRom(file); return true;
            case IMPORT_DRIVER: actions.importDriver(file); return true;
            case EXPORT_SAVES: actions.exportSaves(file); return true;
            case RESTORE_SAVES: actions.restoreSaves(file); return true;
            case EXPORT_DIAGNOSTICS: actions.exportDiagnostics(file); return true;
            default: return false;
        }
    }
}

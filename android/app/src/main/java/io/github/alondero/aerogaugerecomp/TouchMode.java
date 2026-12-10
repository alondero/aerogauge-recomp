package io.github.alondero.aerogaugerecomp;

/** The on-screen driving controls setting, stored as the int that earlier releases wrote. */
final class TouchMode {
    static final String STORE = "player", KEY = "touch";
    static final int AUTO = 0, ALWAYS = 1, NEVER = 2;
    static final int[] MODES = {AUTO, ALWAYS, NEVER};

    private TouchMode() {}

    static int normalize(int stored) {
        return stored == ALWAYS || stored == NEVER ? stored : AUTO;
    }

    static String name(int mode) {
        switch (normalize(mode)) {
            case ALWAYS: return "Always";
            case NEVER: return "Never";
            default: return "Auto";
        }
    }

    static String summary(int mode) {
        switch (normalize(mode)) {
            case ALWAYS: return "Always shown, even with a gamepad connected.";
            case NEVER: return "Driving controls hidden. The Menu button stays on screen.";
            default: return "Hidden while a gamepad is connected. The Menu button stays on screen.";
        }
    }

    static boolean hidden(int mode, boolean gamepadConnected) {
        int normalized = normalize(mode);
        return normalized == NEVER || normalized == AUTO && gamepadConnected;
    }
}

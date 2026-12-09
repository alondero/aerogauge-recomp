package io.github.alondero.aerogaugerecomp;

import java.util.HashSet;
import java.util.Set;

public final class TouchModeTest {
    private static void check(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }

    public static void main(String[] args) {
        check(TouchMode.AUTO == 0 && TouchMode.ALWAYS == 1 && TouchMode.NEVER == 2,
            "stored values match what earlier releases saved");
        check(TouchMode.MODES.length == 3 && TouchMode.MODES[0] == TouchMode.AUTO
            && TouchMode.MODES[1] == TouchMode.ALWAYS && TouchMode.MODES[2] == TouchMode.NEVER,
            "the launcher offers Auto, Always, Never in that order");
        check(TouchMode.normalize(-1) == TouchMode.AUTO && TouchMode.normalize(7) == TouchMode.AUTO,
            "an unknown stored value is treated as Auto");
        check(TouchMode.name(TouchMode.AUTO).equals("Auto") && TouchMode.name(TouchMode.ALWAYS).equals("Always")
            && TouchMode.name(TouchMode.NEVER).equals("Never"), "each choice has its label");
        check(TouchMode.summary(42).equals(TouchMode.summary(TouchMode.AUTO)), "an unknown value is described as Auto");
        Set<String> summaries = new HashSet<>();
        for (int mode : TouchMode.MODES) summaries.add(TouchMode.summary(mode));
        check(summaries.size() == 3, "each choice has its own description");
        check(TouchMode.summary(TouchMode.NEVER).contains("Menu"), "Never says the Menu button stays");
        check(TouchMode.hidden(TouchMode.NEVER, false) && TouchMode.hidden(TouchMode.NEVER, true), "Never always hides");
        check(!TouchMode.hidden(TouchMode.ALWAYS, true) && !TouchMode.hidden(TouchMode.ALWAYS, false), "Always never hides");
        check(TouchMode.hidden(TouchMode.AUTO, true) && !TouchMode.hidden(TouchMode.AUTO, false), "Auto hides only with a gamepad");
        System.out.println("OK");
    }
}

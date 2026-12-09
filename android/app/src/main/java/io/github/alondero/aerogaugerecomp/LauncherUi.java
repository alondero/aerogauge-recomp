package io.github.alondero.aerogaugerecomp;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * The launcher's look, taken from the fan art: the orange disc behind the craft
 * is the accent, the logo's chrome lilac is the secondary text, and the craft's
 * sky blue marks a verified ROM. Views are built in code; no layout resources.
 */
final class LauncherUi {
    static final int ACCENT = 0xFFFF8C1A, INK = 0xFFEEF2FC, MUTED = 0xFFA3AECB, LINE = 0xFF253049;
    static final int GROUND = 0xFF0A0F1D, FOCUS = 0xFF16203A, READY = 0xFF6EC1FF;
    private static final int RAIL_TOP = 0xFF060913, RAIL_BOTTOM = 0xFF0C1630;
    private static final int ON_ACCENT = 0xFF1A0C02, PRESSED = 0x33FFFFFF;
    static final float DISABLED = 0.38f;

    private final Context context;
    private final float density;
    final Typeface regular, bold;

    LauncherUi(Context context) {
        this.context = context;
        density = context.getResources().getDisplayMetrics().density;
        regular = font("assets/LatoLatin-Regular.ttf", Typeface.create("sans-serif", Typeface.NORMAL));
        bold = font("assets/LatoLatin-Bold.ttf", Typeface.create("sans-serif", Typeface.BOLD));
    }

    private Typeface font(String asset, Typeface fallback) {
        try { return Typeface.createFromAsset(context.getAssets(), asset); }
        catch (RuntimeException missing) { return fallback; }
    }

    int dp(float value) { return Math.round(value * density); }

    TextView text(CharSequence value, float sp, int color, boolean strong) {
        TextView view = new TextView(context);
        view.setText(value);
        view.setTextSize(sp);
        view.setTextColor(color);
        view.setTypeface(strong ? bold : regular);
        view.setLineSpacing(0, 1.15f);
        return view;
    }

    TextView eyebrow(CharSequence value, int color) {
        TextView view = text(value, 12, color, true);
        view.setAllCaps(true);
        view.setLetterSpacing(0.14f);
        return view;
    }

    TextView sectionHeading(CharSequence value) {
        TextView view = eyebrow(value, MUTED);
        view.setPadding(dp(20), dp(28), dp(20), dp(8));
        view.setAccessibilityHeading(true);
        return view;
    }

    android.view.View divider() {
        android.view.View line = new android.view.View(context);
        line.setBackgroundColor(LINE);
        line.setLayoutParams(new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, dp(1))));
        return line;
    }

    private GradientDrawable shape(int fill, int stroke, float radiusDp) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(fill);
        shape.setCornerRadius(dp(radiusDp));
        if (stroke != 0) shape.setStroke(dp(2), stroke);
        return shape;
    }

    private Button button(CharSequence label, float sp, int minHeightDp) {
        Button button = new Button(context);
        button.setText(label);
        button.setAllCaps(false);
        button.setTextSize(sp);
        button.setTypeface(bold);
        button.setStateListAnimator(null);
        button.setMinHeight(dp(minHeightDp));
        button.setMinimumHeight(dp(minHeightDp));
        button.setPadding(dp(20), dp(8), dp(20), dp(8));
        return button;
    }

    /** The one filled button on screen: Import ROM on first run, Play afterwards. */
    Button primaryButton(CharSequence label) {
        Button button = button(label, 18, 56);
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] {-android.R.attr.state_enabled}, shape(LINE, 0, 14));
        states.addState(new int[] {android.R.attr.state_focused}, shape(ACCENT, INK, 14));
        states.addState(new int[0], shape(ACCENT, 0, 14));
        button.setBackground(new RippleDrawable(ColorStateList.valueOf(PRESSED), states, null));
        button.setTextColor(new ColorStateList(
            new int[][] {{-android.R.attr.state_enabled}, {}}, new int[] {MUTED, ON_ACCENT}));
        return button;
    }

    Button choiceButton(CharSequence label) {
        Button button = button(label, 15, 48);
        button.setPadding(dp(8), dp(8), dp(8), dp(8));
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] {android.R.attr.state_selected, android.R.attr.state_focused}, shape(ACCENT, INK, 10));
        states.addState(new int[] {android.R.attr.state_selected}, shape(ACCENT, 0, 10));
        states.addState(new int[] {android.R.attr.state_focused}, shape(FOCUS, ACCENT, 10));
        states.addState(new int[0], shape(0, 0, 10));
        button.setBackground(new RippleDrawable(ColorStateList.valueOf(PRESSED), states, shape(0xFFFFFFFF, 0, 10)));
        button.setTextColor(new ColorStateList(
            new int[][] {{android.R.attr.state_selected}, {}}, new int[] {ON_ACCENT, INK}));
        return button;
    }

    LinearLayout choiceGroup() {
        LinearLayout group = new LinearLayout(context);
        group.setOrientation(LinearLayout.HORIZONTAL);
        group.setBackground(shape(0, LINE, 12));
        group.setPadding(dp(3), dp(3), dp(3), dp(3));
        return group;
    }

    /** Night sky deepening toward the horizon, with the art's orange glowing behind the logo. */
    Drawable railBackground(int glowRadiusPx) {
        GradientDrawable sky = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[] {RAIL_TOP, RAIL_BOTTOM});
        GradientDrawable glow = new GradientDrawable();
        glow.setGradientType(GradientDrawable.RADIAL_GRADIENT);
        glow.setColors(new int[] {0x40FF8C1A, 0x14FF8C1A, 0x00FF8C1A});
        glow.setGradientRadius(glowRadiusPx);
        glow.setGradientCenter(0.5f, 0.3f);
        return new LayerDrawable(new Drawable[] {sky, glow});
    }

    /** A tappable list entry: title, explanation and a chevron. */
    final class Row extends LinearLayout {
        final TextView title, detail;

        Row(CharSequence name, CharSequence explanation) {
            super(context);
            setOrientation(HORIZONTAL);
            setGravity(Gravity.CENTER_VERTICAL);
            setMinimumHeight(dp(68));
            setPadding(dp(20), dp(14), dp(16), dp(14));
            setClickable(true);
            setFocusable(true);

            LayerDrawable focused = new LayerDrawable(new Drawable[] {new ColorDrawable(ACCENT), new ColorDrawable(FOCUS)});
            focused.setLayerInset(1, dp(4), 0, 0, 0);
            StateListDrawable states = new StateListDrawable();
            states.addState(new int[] {android.R.attr.state_focused}, focused);
            states.addState(new int[0], new ColorDrawable(0));
            setBackground(new RippleDrawable(ColorStateList.valueOf(PRESSED), states, new ColorDrawable(0xFFFFFFFF)));

            LinearLayout words = new LinearLayout(context);
            words.setOrientation(VERTICAL);
            title = text(name, 17, INK, true);
            detail = text(explanation, 14, MUTED, false);
            detail.setPadding(0, dp(3), 0, 0);
            words.addView(title);
            words.addView(detail);
            addView(words, new LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));

            TextView chevron = text("›", 24, ACCENT, true);
            chevron.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
            chevron.setPadding(dp(12), 0, dp(4), 0);
            addView(chevron);
        }

        @Override public CharSequence getAccessibilityClassName() { return Button.class.getName(); }

        @Override public void setEnabled(boolean enabled) {
            super.setEnabled(enabled);
            setFocusable(enabled);
            setAlpha(enabled ? 1f : DISABLED);
        }
    }

    Row row(CharSequence title, CharSequence detail) { return new Row(title, detail); }
}

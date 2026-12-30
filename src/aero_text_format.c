#include "aero_guest_math.h"
#include "aero_guest_sdk.h"

enum {
    FIELD_VALUE = 0x00,
    FIELD_TEXT = 0x08,
    FIELD_PREFIX_LENGTH = 0x0C,
    FIELD_LEADING_ZEROS = 0x10,
    FIELD_LENGTH = 0x14,
    FIELD_MIDDLE_ZEROS = 0x18,
    FIELD_TAIL_LENGTH = 0x1C,
    FIELD_TRAILING_ZEROS = 0x20,
    FIELD_PRECISION = 0x24,
    FIELD_WIDTH = 0x28,
    FIELD_WRITTEN = 0x2C,
    FIELD_FLAGS = 0x30,
    FIELD_SIZE = 0x34,

    WIDE_HIGH = 0,
    WIDE_LOW = 4,
    WIDE_SIZE = 8,
    WORD_ALIGN_MASK = 3,
    WIDE_ALIGN_MASK = 7,

    DOUBLE_EXPONENT = 0,
    DOUBLE_FRACTION_HIGH = 2,
    DOUBLE_FRACTION_MIDDLE = 4,
    DOUBLE_FRACTION_LOW = 6,

    ARGUMENT_IN_FIRST_FLOAT = 1,
    ARGUMENT_IN_SECOND_FLOAT = 2,
    FIRST_FLOAT_STEP = 7,
    FIRST_FLOAT_BACK = 0x16,
    SECOND_FLOAT_STEP = 10,
    SECOND_FLOAT_BACK = 0x28,

    DIVIDE_BY_ZERO_BREAK = 0x28,
    DIVIDE_OVERFLOW_BREAK = 0x44,
    DIVIDE_WORDS_BY_ZERO_BREAK = 0x14,
    DIVIDE_WORDS_OVERFLOW_BREAK = 0x2C,

    FLAG_SPACE = 1,
    FLAG_PLUS = 2,
    FLAG_LEFT = 4,
    FLAG_ALTERNATE = 8,
    FLAG_ZERO = 16,

    PADDING_CHUNK = 32,
    DIGITS_PER_STEP = 8,
    EXPONENT_SIGN = 1,
    EXPONENT_DIGITS = 2,
    MAX_DIGITS = 19,
};

static int32_t field_value(uint8_t* rdram, gpr field, int32_t offset) { return MEM_W(offset, field); }

static void add_to_field(uint8_t* rdram, gpr field, int32_t offset, int32_t amount) {
    MEM_W(offset, field) = (int32_t)((uint32_t)MEM_W(offset, field) + (uint32_t)amount);
}

static int has_flag(uint8_t* rdram, gpr field, int32_t flag) { return (MEM_W(FIELD_FLAGS, field) & flag) != 0; }

static int is_zero_padded(uint8_t* rdram, gpr field) {
    return (MEM_W(FIELD_FLAGS, field) & (FLAG_LEFT | FLAG_ZERO)) == FLAG_ZERO;
}

static void copy_text(uint8_t* rdram, gpr target, gpr source, int32_t length) {
    for (uint32_t i = 0; i < (uint32_t)length; ++i) POINTEE_B(ADD32(target, i)) = POINTEE_B(ADD32(source, i));
}

static void append_character(uint8_t* rdram, gpr field, int32_t length_offset, gpr text, uint8_t character) {
    POINTEE_B(ADD32(text, MEM_W(length_offset, field))) = (int8_t)character;
    add_to_field(rdram, field, length_offset, 1);
}

static void append_body(uint8_t* rdram, gpr field, uint8_t character) {
    append_character(rdram, field, FIELD_LENGTH, MEM_W(FIELD_TEXT, field), character);
}

static void copy_to_body(uint8_t* rdram, gpr field, gpr source, int32_t length) {
    copy_text(rdram, ADD32(MEM_W(FIELD_TEXT, field), MEM_W(FIELD_LENGTH, field)), source, length);
}

static uint64_t load_wide(uint8_t* rdram, gpr address) {
    const uint32_t high = (uint32_t)MEM_W(WIDE_HIGH, address);
    return (uint64_t)high << 32 | (uint32_t)MEM_W(WIDE_LOW, address);
}

static void store_wide(uint8_t* rdram, gpr address, uint64_t value) {
    MEM_W(WIDE_HIGH, address) = (int32_t)(value >> 32);
    MEM_W(WIDE_LOW, address) = (int32_t)value;
}

static int is_digit(uint8_t character) { return character >= '0' && character <= '9'; }

static void format_integer(uint8_t* rdram, gpr field, uint8_t kind) {
    enum { MAX_LENGTH = 24 };
    const gpr digits = kind == 'X' ? UPPER_DIGITS : LOWER_DIGITS;
    const uint32_t base = kind == 'o' ? 8 : kind == 'x' || kind == 'X' ? 16 : 10;
    uint8_t text[MAX_LENGTH];
    int32_t start = MAX_LENGTH;
    uint64_t value = load_wide(rdram, field);
    if ((kind == 'd' || kind == 'i') && (int64_t)value < 0) value = 0 - value;
    if (value != 0 || MEM_W(FIELD_PRECISION, field) != 0) text[--start] = MEM_BU(value % base, digits);
    value /= base;
    store_wide(rdram, field, value);
    while (value != 0 && start > 0) {
        const uint32_t digit = (uint32_t)(value % base);
        value /= base;
        store_wide(rdram, field, value);
        text[--start] = MEM_BU(digit, digits);
    }
    const int32_t length = MAX_LENGTH - start;
    MEM_W(FIELD_LENGTH, field) = length;
    const gpr target = MEM_W(FIELD_TEXT, field);
    for (int32_t i = 0; i < length; ++i) POINTEE_B(ADD32(target, i)) = (int8_t)text[start + i];

    const int32_t shown = MEM_W(FIELD_LENGTH, field);
    const int32_t precision = MEM_W(FIELD_PRECISION, field);
    if (shown < precision) MEM_W(FIELD_LEADING_ZEROS, field) = precision - shown;
    if (precision < 0 && is_zero_padded(rdram, field)) {
        const int32_t zeros = MEM_W(FIELD_LEADING_ZEROS, field);
        const int32_t room = MEM_W(FIELD_WIDTH, field) - MEM_W(FIELD_PREFIX_LENGTH, field) - zeros - shown;
        if (room > 0) MEM_W(FIELD_LEADING_ZEROS, field) = zeros + room;
    }
}

void aero_format_integer(uint8_t* rdram, recomp_context* ctx) { format_integer(rdram, ctx->r4, (uint8_t)ctx->r5); }

static int needs_point(uint8_t* rdram, gpr field) {
    return MEM_W(FIELD_PRECISION, field) > 0 || has_flag(rdram, field, FLAG_ALTERNATE);
}

static void limit_precision(uint8_t* rdram, gpr field, int32_t digits) {
    if (digits < MEM_W(FIELD_PRECISION, field)) MEM_W(FIELD_PRECISION, field) = digits;
}

static void reduce_precision(uint8_t* rdram, gpr field, int32_t digits) {
    const int32_t precision = MEM_W(FIELD_PRECISION, field) - digits;
    MEM_W(FIELD_PRECISION, field) = precision < 0 ? 0 : precision;
}

typedef struct { gpr text; int16_t count, exponent; } Digits;

static void arrange_fraction(uint8_t* rdram, gpr field, Digits digits) {
    append_body(rdram, field, '0');
    if (needs_point(rdram, field)) append_body(rdram, field, '.');
    const int32_t precision = MEM_W(FIELD_PRECISION, field);
    int16_t places = digits.exponent;
    if (precision < -places) places = (int16_t)-precision;
    MEM_W(FIELD_MIDDLE_ZEROS, field) = -places;
    const int32_t left = precision + places;
    MEM_W(FIELD_PRECISION, field) = left;
    const int16_t count = left < digits.count ? (int16_t)left : digits.count;
    MEM_W(FIELD_TAIL_LENGTH, field) = count;
    copy_to_body(rdram, field, digits.text, count);
    MEM_W(FIELD_TRAILING_ZEROS, field) = MEM_W(FIELD_PRECISION, field) - count;
}

static void arrange_whole(uint8_t* rdram, gpr field, Digits digits) {
    copy_to_body(rdram, field, digits.text, digits.count);
    add_to_field(rdram, field, FIELD_LENGTH, digits.count);
    MEM_W(FIELD_MIDDLE_ZEROS, field) = digits.exponent - digits.count;
    if (needs_point(rdram, field)) {
        ELEMENT_B(MEM_W(FIELD_TEXT, field), MEM_W(FIELD_LENGTH, field)) = '.';
        add_to_field(rdram, field, FIELD_TAIL_LENGTH, 1);
    }
    MEM_W(FIELD_TRAILING_ZEROS, field) = MEM_W(FIELD_PRECISION, field);
}

static void append_decimals(uint8_t* rdram, gpr field, gpr text, int16_t count) {
    const int32_t precision = MEM_W(FIELD_PRECISION, field);
    if (precision < count) count = (int16_t)precision;
    copy_to_body(rdram, field, text, count);
    const int32_t zeros = MEM_W(FIELD_PRECISION, field) - count;
    add_to_field(rdram, field, FIELD_LENGTH, count);
    MEM_W(FIELD_MIDDLE_ZEROS, field) = zeros;
}

static void arrange_split(uint8_t* rdram, gpr field, Digits digits) {
    copy_to_body(rdram, field, digits.text, digits.exponent);
    add_to_field(rdram, field, FIELD_LENGTH, digits.exponent);
    if (needs_point(rdram, field)) append_body(rdram, field, '.');
    append_decimals(rdram, field, ADD32(digits.text, digits.exponent), (int16_t)(digits.count - digits.exponent));
}

static void arrange_exponent(uint8_t* rdram, gpr field, Digits digits, uint8_t mark) {
    append_body(rdram, field, POINTEE_BU(digits.text));
    if (needs_point(rdram, field)) append_body(rdram, field, '.');
    if (MEM_W(FIELD_PRECISION, field) > 0) {
        append_decimals(rdram, field, ELEMENT_ADDRESS_B(digits.text, 1), (int16_t)(digits.count - 1));
    }
    gpr end = ADD32(MEM_W(FIELD_TEXT, field), MEM_W(FIELD_LENGTH, field));
    int16_t exponent = digits.exponent;
    POINTEE_B(end) = (int8_t)mark;
    MEM_B(EXPONENT_SIGN, end) = exponent < 0 ? '-' : '+';
    end = ADD32(end, EXPONENT_DIGITS);
    if (exponent < 0) exponent = (int16_t)-exponent;
    int started = 0;
    for (int16_t unit = 1000; unit > 0; unit /= 10) {
        if (unit > 10 && exponent < unit && !started) continue;
        started = 1;
        POINTEE_B(end) = (int8_t)(exponent / unit + '0');
        exponent = (int16_t)(exponent % unit);
        end = ELEMENT_ADDRESS_B(end, 1);
    }
    MEM_W(FIELD_TAIL_LENGTH, field) =
        (int32_t)(SUB32(SUB32(end, MEM_W(FIELD_TEXT, field)), MEM_W(FIELD_LENGTH, field)));
}

static void pad_with_zeros(uint8_t* rdram, gpr field) {
    if (!is_zero_padded(rdram, field)) return;
    const int32_t used = MEM_W(FIELD_PREFIX_LENGTH, field) + MEM_W(FIELD_LENGTH, field) +
                         MEM_W(FIELD_MIDDLE_ZEROS, field) + MEM_W(FIELD_TAIL_LENGTH, field) +
                         MEM_W(FIELD_TRAILING_ZEROS, field);
    const int32_t width = MEM_W(FIELD_WIDTH, field);
    if (used < width) MEM_W(FIELD_LEADING_ZEROS, field) = width - used;
}

static void arrange_double(uint8_t* rdram, gpr field, uint8_t kind, Digits digits) {
    const int general = kind == 'g' || kind == 'G';
    if (digits.count <= 0) {
        digits.count = 1;
        digits.text = ZERO_TEXT;
    }
    if (kind == 'f' || (general && digits.exponent >= -4 && digits.exponent < MEM_W(FIELD_PRECISION, field))) {
        ++digits.exponent;
        if (general) {
            if (!has_flag(rdram, field, FLAG_ALTERNATE)) limit_precision(rdram, field, digits.count);
            reduce_precision(rdram, field, digits.exponent);
        }
        if (digits.exponent <= 0) arrange_fraction(rdram, field, digits);
        else if (digits.count < digits.exponent) arrange_whole(rdram, field, digits);
        else arrange_split(rdram, field, digits);
    } else {
        if (general) {
            limit_precision(rdram, field, digits.count);
            reduce_precision(rdram, field, 1);
            kind = kind == 'g' ? 'e' : 'E';
        }
        arrange_exponent(rdram, field, digits, kind);
    }
    pad_with_zeros(rdram, field);
}

void aero_arrange_double(uint8_t* rdram, recomp_context* ctx) {
    const Digits digits = {ctx->r17, (int16_t)ctx->r19, (int16_t)ctx->r18};
    arrange_double(rdram, ctx->r16, (uint8_t)ctx->r20, digits);
}

typedef enum { DOUBLE_ZERO, DOUBLE_INFINITE, DOUBLE_NOT_A_NUMBER, DOUBLE_FINITE } DoubleClass;

static DoubleClass split_double(uint8_t* rdram, gpr field, int16_t* exponent) {
    enum { EXPONENT_MASK = 0x7FF, EXPONENT_BIAS = 0x3FE };
    const uint16_t high = MEM_HU(DOUBLE_EXPONENT, field);
    const int32_t raw = high >> 4 & EXPONENT_MASK;
    *exponent = 0;
    if (raw == EXPONENT_MASK) {
        const int fraction = (high & 0xF) != 0 || MEM_HU(DOUBLE_FRACTION_HIGH, field) != 0 ||
                             MEM_HU(DOUBLE_FRACTION_MIDDLE, field) != 0 || MEM_HU(DOUBLE_FRACTION_LOW, field) != 0;
        return fraction ? DOUBLE_NOT_A_NUMBER : DOUBLE_INFINITE;
    }
    if (raw == 0) return DOUBLE_ZERO;
    MEM_H(DOUBLE_EXPONENT, field) = (int16_t)((high & 0x800F) | 0x3FF0);
    *exponent = (int16_t)(raw - EXPONENT_BIAS);
    return DOUBLE_FINITE;
}

static double scale_by_powers(uint8_t* rdram, double value, int32_t power) {
    for (int32_t entry = 0; power > 0; power >>= 1, ++entry) {
        if (power & 1) value *= aero_guest_load_f64(rdram, POWERS_OF_TEN, entry * WIDE_SIZE);
    }
    return value;
}

static double scale_to_digits(uint8_t* rdram, double value, int16_t* exponent) {
    const int32_t estimate = (int16_t)(*exponent * 30103 / 100000 - 4);
    if (estimate < 0) {
        const int32_t power = (3 - estimate) & ~3;
        *exponent = (int16_t)-power;
        return scale_by_powers(rdram, value, power);
    }
    *exponent = (int16_t)(estimate & ~3);
    return value / scale_by_powers(rdram, 1.0, *exponent);
}

static int32_t write_digits(uint8_t* rdram, gpr text, double value, int32_t wanted) {
    int32_t written = 0;
    while (wanted > 0 && value > 0.0) {
        int32_t part = (int32_t)value;
        wanted -= DIGITS_PER_STEP;
        if (wanted > 0) value = (value - (double)part) * 100000000.0;
        for (int i = DIGITS_PER_STEP - 1; i >= 0; --i) {
            POINTEE_B(ADD32(text, written + i)) = part > 0 ? (int8_t)(part % 10 + '0') : '0';
            part = part > 0 ? part / 10 : 0;
        }
        written += DIGITS_PER_STEP;
    }
    return written;
}

static Digits round_digits(uint8_t* rdram, Digits digits, int32_t wanted) {
    int16_t count = digits.count < (int16_t)wanted ? digits.count : (int16_t)wanted;
    if (count > 0) {
        const int round_up = count < digits.count && POINTEE_BU(ADD32(digits.text, count)) >= '5';
        const uint8_t dropped = round_up ? '9' : '0';
        int32_t last = count - 1;
        while (POINTEE_BU(ADD32(digits.text, last)) == dropped) {
            --count;
            --last;
        }
        if (round_up) POINTEE_B(ADD32(digits.text, last)) = POINTEE_BU(ADD32(digits.text, last)) + 1;
        if (last < 0) {
            digits.text = ELEMENT_ADDRESS_B(digits.text, -1);
            ++count;
            ++digits.exponent;
        }
    }
    digits.count = count;
    return digits;
}

static void format_double(uint8_t* rdram, recomp_context* ctx, gpr field, uint8_t kind) {
    enum { FRAME = 0xD0, DIGITS = 0xB0 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr buffer = ADD32(ctx->r29, DIGITS);
    const int32_t precision = MEM_W(FIELD_PRECISION, field);
    const double value = aero_guest_load_f64(rdram, field, FIELD_VALUE);
    if (precision < 0) MEM_W(FIELD_PRECISION, field) = 6;
    else if (precision == 0 && (kind == 'g' || kind == 'G')) MEM_W(FIELD_PRECISION, field) = 1;

    Digits digits = {ELEMENT_ADDRESS_B(buffer, 1), 0, 0};
    const DoubleClass class = split_double(rdram, field, &digits.exponent);
    if (class == DOUBLE_NOT_A_NUMBER || class == DOUBLE_INFINITE) {
        MEM_W(FIELD_LENGTH, field) = 3;
        copy_text(rdram, MEM_W(FIELD_TEXT, field), class == DOUBLE_INFINITE ? INFINITE_TEXT : NOT_A_NUMBER, 3);
        ctx->r29 = caller_stack;
        return;
    }
    if (class == DOUBLE_FINITE) {
        const double scaled = scale_to_digits(rdram, value < 0.0 ? -value : value, &digits.exponent);
        const int32_t shown = MEM_W(FIELD_PRECISION, field);
        const int32_t wanted = shown + (kind == 'f' ? digits.exponent + 10 : 6);
        POINTEE_B(buffer) = '0';
        digits.count = (int16_t)write_digits(rdram, digits.text, scaled, wanted < MAX_DIGITS ? wanted : MAX_DIGITS);
        digits.exponent += DIGITS_PER_STEP - 1;
        while (POINTEE_BU(digits.text) == '0') {
            digits.text = ELEMENT_ADDRESS_B(digits.text, 1);
            --digits.count;
            --digits.exponent;
        }
        const int32_t whole = kind == 'f' ? digits.exponent + 1 : kind == 'e' || kind == 'E' ? 1 : 0;
        digits = round_digits(rdram, digits, whole + MEM_W(FIELD_PRECISION, field));
    }
    arrange_double(rdram, field, kind, digits);
    ctx->r29 = caller_stack;
}

void aero_format_double(uint8_t* rdram, recomp_context* ctx) {
    format_double(rdram, ctx, ctx->r4, (uint8_t)ctx->r5);
}

static gpr next_word_argument(uint8_t* rdram, gpr arguments) {
    const gpr argument = ADD32(POINTEE_W(arguments), WORD_ALIGN_MASK) & ~(gpr)WORD_ALIGN_MASK;
    POINTEE_W(arguments) = (int32_t)ADD32(argument, WORD_SIZE);
    return argument;
}

static int32_t next_word(uint8_t* rdram, gpr arguments) { return POINTEE_W(next_word_argument(rdram, arguments)); }

static gpr next_double_argument(uint8_t* rdram, gpr arguments) {
    const gpr position = POINTEE_W(arguments);
    if (position & ARGUMENT_IN_FIRST_FLOAT) {
        POINTEE_W(arguments) = (int32_t)ADD32(position, FIRST_FLOAT_STEP);
        return ADD32(position, FIRST_FLOAT_STEP - FIRST_FLOAT_BACK - WIDE_SIZE);
    }
    if (position & ARGUMENT_IN_SECOND_FLOAT) {
        POINTEE_W(arguments) = (int32_t)ADD32(position, SECOND_FLOAT_STEP);
        return ADD32(position, SECOND_FLOAT_STEP - SECOND_FLOAT_BACK - WIDE_SIZE);
    }
    const gpr argument = ADD32(position, WIDE_ALIGN_MASK) & ~(gpr)WIDE_ALIGN_MASK;
    POINTEE_W(arguments) = (int32_t)ADD32(argument, WIDE_SIZE);
    return argument;
}

static void load_integer(uint8_t* rdram, gpr field, gpr arguments, int is_signed) {
    const uint8_t size = MEM_BU(FIELD_SIZE, field);
    if (size == 'L') {
        const gpr argument = ADD32(POINTEE_W(arguments), WIDE_ALIGN_MASK) & ~(gpr)WIDE_ALIGN_MASK;
        POINTEE_W(arguments) = (int32_t)ADD32(argument, WIDE_SIZE);
        store_wide(rdram, field, load_wide(rdram, argument));
    } else {
        store_wide(rdram, field, (uint64_t)(int64_t)next_word(rdram, arguments));
    }
    const uint8_t stored_size = MEM_BU(FIELD_SIZE, field);
    const uint32_t low = (uint32_t)MEM_W(FIELD_VALUE + WIDE_LOW, field);
    if (stored_size == 'h') store_wide(rdram, field, is_signed ? (uint64_t)(int64_t)(int16_t)low : (low & 0xFFFF));
    else if (stored_size == 0 && !is_signed) store_wide(rdram, field, low);
}

static void add_sign(uint8_t* rdram, gpr field, gpr prefix, int negative) {
    if (negative) append_character(rdram, field, FIELD_PREFIX_LENGTH, prefix, '-');
    else if (has_flag(rdram, field, FLAG_PLUS)) append_character(rdram, field, FIELD_PREFIX_LENGTH, prefix, '+');
    else if (has_flag(rdram, field, FLAG_SPACE)) append_character(rdram, field, FIELD_PREFIX_LENGTH, prefix, ' ');
}

static void put_text_after_prefix(uint8_t* rdram, gpr field, gpr prefix) {
    MEM_W(FIELD_TEXT, field) = (int32_t)ADD32(prefix, MEM_W(FIELD_PREFIX_LENGTH, field));
}

static void store_written_count(uint8_t* rdram, gpr field, gpr arguments) {
    const uint8_t size = MEM_BU(FIELD_SIZE, field);
    const gpr target = next_word(rdram, arguments);
    const int32_t written = MEM_W(FIELD_WRITTEN, field);
    if (size == 'h') POINTEE_H(target) = (int16_t)written;
    else if (size == 'L') store_wide(rdram, target, (uint32_t)written);
    else POINTEE_W(target) = written;
}

static void load_string(uint8_t* rdram, gpr field, gpr arguments) {
    const gpr text = next_word(rdram, arguments);
    int32_t length = 0;
    MEM_W(FIELD_TEXT, field) = (int32_t)text;
    while (POINTEE_BU(ADD32(text, length)) != 0) ++length;
    const int32_t precision = MEM_W(FIELD_PRECISION, field);
    MEM_W(FIELD_LENGTH, field) = precision >= 0 && precision < length ? precision : length;
}

static void format_field(uint8_t* rdram, recomp_context* ctx, gpr field, uint8_t kind, gpr arguments, gpr prefix) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    for (int32_t offset = FIELD_PREFIX_LENGTH; offset <= FIELD_TRAILING_ZEROS; offset += WORD_SIZE) {
        MEM_W(offset, field) = 0;
    }
    switch (kind) {
        case 'c': {
            const gpr argument = next_word_argument(rdram, arguments);
            append_character(rdram, field, FIELD_PREFIX_LENGTH, prefix, (uint8_t)POINTEE_W(argument));
            break;
        }
        case 'd':
        case 'i':
            load_integer(rdram, field, arguments, 1);
            add_sign(rdram, field, prefix, MEM_W(FIELD_VALUE, field) < 0);
            put_text_after_prefix(rdram, field, prefix);
            format_integer(rdram, field, kind);
            break;
        case 'o':
        case 'u':
        case 'x':
        case 'X':
            load_integer(rdram, field, arguments, 0);
            if (has_flag(rdram, field, FLAG_ALTERNATE)) {
                append_character(rdram, field, FIELD_PREFIX_LENGTH, prefix, '0');
                if (kind == 'x' || kind == 'X') append_character(rdram, field, FIELD_PREFIX_LENGTH, prefix, kind);
            }
            put_text_after_prefix(rdram, field, prefix);
            format_integer(rdram, field, kind);
            break;
        case 'e':
        case 'f':
        case 'g':
        case 'E':
        case 'G':
            store_wide(rdram, field, load_wide(rdram, next_double_argument(rdram, arguments)));
            add_sign(rdram, field, prefix, MEM_HU(FIELD_VALUE, field) & 0x8000);
            put_text_after_prefix(rdram, field, prefix);
            format_double(rdram, ctx, field, kind);
            break;
        case 'n':
            store_written_count(rdram, field, arguments);
            break;
        case 'p':
            store_wide(rdram, field, (uint64_t)(int64_t)next_word(rdram, arguments));
            put_text_after_prefix(rdram, field, prefix);
            format_integer(rdram, field, 'x');
            break;
        case 's':
            load_string(rdram, field, arguments);
            break;
        default:
            append_character(rdram, field, FIELD_PREFIX_LENGTH, prefix, kind);
            break;
    }
    ctx->r29 = caller_stack;
}

void aero_format_field(uint8_t* rdram, recomp_context* ctx) {
    format_field(rdram, ctx, ctx->r16, (uint8_t)ctx->r5, ctx->r6, ctx->r7);
}

typedef struct {
    uint8_t* rdram;
    recomp_context* ctx;
    uint32_t write;
    gpr target, field;
} TextOutput;

static int write_text(TextOutput* output, gpr text, int32_t length) {
    output->target =
        aero_guest_result(output->rdram, output->ctx, output->write, output->target, text, length, output->ctx->r7);
    return output->target != 0;
}

static int write_part(TextOutput* output, gpr text, int32_t length_offset) {
    uint8_t* rdram = output->rdram;
    const int32_t length = MEM_W(length_offset, output->field);
    if (length <= 0) return 1;
    if (!write_text(output, text, length)) return 0;
    add_to_field(rdram, output->field, FIELD_WRITTEN, MEM_W(length_offset, output->field));
    return 1;
}

static int write_padding(TextOutput* output, gpr padding, int32_t length) {
    while (length > 0) {
        const int32_t chunk = length > PADDING_CHUNK ? PADDING_CHUNK : length;
        if (!write_text(output, padding, chunk)) return 0;
        add_to_field(output->rdram, output->field, FIELD_WRITTEN, chunk);
        length -= chunk;
    }
    return 1;
}

static int write_field(TextOutput* output, gpr prefix) {
    uint8_t* rdram = output->rdram;
    const gpr field = output->field;
    int32_t used = 0;
    for (int32_t offset = FIELD_PREFIX_LENGTH; offset <= FIELD_TRAILING_ZEROS; offset += WORD_SIZE) {
        used += field_value(rdram, field, offset);
    }
    add_to_field(rdram, field, FIELD_WIDTH, -used);
    if (!has_flag(rdram, field, FLAG_LEFT) &&
        !write_padding(output, PADDING_SPACES, MEM_W(FIELD_WIDTH, field))) return 0;
    if (!write_part(output, prefix, FIELD_PREFIX_LENGTH)) return 0;
    if (!write_padding(output, PADDING_ZEROS, MEM_W(FIELD_LEADING_ZEROS, field))) return 0;
    if (!write_part(output, MEM_W(FIELD_TEXT, field), FIELD_LENGTH)) return 0;
    if (!write_padding(output, PADDING_ZEROS, MEM_W(FIELD_MIDDLE_ZEROS, field))) return 0;
    const gpr tail = ADD32(MEM_W(FIELD_TEXT, field), MEM_W(FIELD_LENGTH, field));
    if (!write_part(output, tail, FIELD_TAIL_LENGTH)) return 0;
    if (!write_padding(output, PADDING_ZEROS, MEM_W(FIELD_TRAILING_ZEROS, field))) return 0;
    return !has_flag(rdram, field, FLAG_LEFT) ||
           write_padding(output, PADDING_SPACES, MEM_W(FIELD_WIDTH, field));
}

static gpr find_in(uint8_t* rdram, gpr text, uint8_t wanted) {
    for (;; text = ELEMENT_ADDRESS_B(text, 1)) {
        const uint8_t character = POINTEE_BU(text);
        if (character == wanted) return text;
        if (character == 0) return 0;
    }
}

static int32_t read_number(uint8_t* rdram, gpr* format) {
    int32_t number = 0;
    while (is_digit(POINTEE_BU(*format))) {
        if (number < 999) number = number * 10 + POINTEE_BU(*format) - '0';
        *format = ELEMENT_ADDRESS_B(*format, 1);
    }
    return number;
}

static gpr read_field_options(uint8_t* rdram, gpr format, gpr field, gpr arguments) {
    MEM_W(FIELD_FLAGS, field) = 0;
    for (gpr flag; (flag = find_in(rdram, FLAG_CHARACTERS, POINTEE_BU(format))) != 0;
         format = ELEMENT_ADDRESS_B(format, 1)) {
        const int32_t index = (int32_t)SUB32(flag, FLAG_CHARACTERS);
        MEM_W(FIELD_FLAGS, field) = MEM_W(FIELD_FLAGS, field) | POINTEE_W(ELEMENT_ADDRESS_W(FLAG_BITS, index));
    }
    if (POINTEE_BU(format) == '*') {
        const int32_t width = next_word(rdram, arguments);
        MEM_W(FIELD_WIDTH, field) = width < 0 ? (int32_t)(0u - (uint32_t)width) : width;
        if (width < 0) MEM_W(FIELD_FLAGS, field) = MEM_W(FIELD_FLAGS, field) | FLAG_LEFT;
        format = ELEMENT_ADDRESS_B(format, 1);
    } else {
        MEM_W(FIELD_WIDTH, field) = read_number(rdram, &format);
    }
    if (POINTEE_BU(format) != '.') {
        MEM_W(FIELD_PRECISION, field) = -1;
    } else {
        format = ELEMENT_ADDRESS_B(format, 1);
        if (POINTEE_BU(format) == '*') {
            MEM_W(FIELD_PRECISION, field) = next_word(rdram, arguments);
            format = ELEMENT_ADDRESS_B(format, 1);
        } else {
            MEM_W(FIELD_PRECISION, field) = read_number(rdram, &format);
        }
    }
    uint8_t size = 0;
    if (find_in(rdram, SIZE_CHARACTERS, POINTEE_BU(format)) != 0) {
        size = POINTEE_BU(format);
        format = ELEMENT_ADDRESS_B(format, 1);
    }
    if (size == 'l' && POINTEE_BU(format) == 'l') {
        size = 'L';
        format = ELEMENT_ADDRESS_B(format, 1);
    }
    MEM_B(FIELD_SIZE, field) = (int8_t)size;
    return format;
}

static int32_t format_arguments(TextOutput* output, gpr format, gpr arguments) {
    enum { PREFIX = 0x74, FIELD = 0xA0 };
    uint8_t* rdram = output->rdram;
    recomp_context* ctx = output->ctx;
    const gpr prefix = ADD32(ctx->r29, PREFIX);
    const gpr field = ADD32(ctx->r29, FIELD);
    output->field = field;
    MEM_W(FIELD_WRITTEN, field) = 0;
    for (;;) {
        gpr end = format;
        while (POINTEE_BU(end) != 0 && POINTEE_BU(end) != '%') end = ELEMENT_ADDRESS_B(end, 1);
        const uint8_t stop = POINTEE_BU(end);
        const int32_t plain = (int32_t)SUB32(end, format);
        if (plain > 0) {
            if (!write_text(output, format, plain)) break;
            add_to_field(rdram, field, FIELD_WRITTEN, plain);
        }
        if (stop == 0) break;
        end = read_field_options(rdram, ELEMENT_ADDRESS_B(end, 1), field, arguments);
        format_field(rdram, ctx, field, POINTEE_BU(end), arguments, prefix);
        if (!write_field(output, prefix)) break;
        format = ELEMENT_ADDRESS_B(end, 1);
    }
    return MEM_W(FIELD_WRITTEN, field);
}

void aero_format_arguments(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xD8, ARGUMENTS = STACK_ARGUMENT(3) };
    TextOutput output = {rdram, ctx, (uint32_t)ctx->r4, ctx->r5, 0};
    const gpr format = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr arguments = ADD32(caller_stack, ARGUMENTS);
    POINTEE_W(arguments) = (int32_t)ctx->r7;
    ctx->r2 = format_arguments(&output, format, arguments);
    ctx->r29 = caller_stack;
}

void aero_append_text(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr length = ctx->r6;
    ctx->r2 =
        ADD32(aero_guest_result(rdram, ctx, AERO_ENTRY(aero_copy_memory), ctx->r4, ctx->r5, length, ctx->r7), length);
    ctx->r29 = caller_stack;
}

void aero_format_text(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, FIRST_ARGUMENT = STACK_ARGUMENT(2) };
    const gpr text = ctx->r4;
    const gpr format = ctx->r5;
    MEM_W(STACK_ARGUMENT(2), ctx->r29) = (int32_t)ctx->r6;
    MEM_W(STACK_ARGUMENT(3), ctx->r29) = (int32_t)ctx->r7;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    ctx->r4 = (gpr)(int32_t)AERO_ENTRY(aero_append_text);
    ctx->r5 = text;
    ctx->r6 = format;
    ctx->r7 = ADD32(caller_stack, FIRST_ARGUMENT);
    aero_format_arguments(rdram, ctx);
    const int32_t length = (int32_t)ctx->r2;
    if (length >= 0) POINTEE_B(ADD32(text, length)) = 0;
    ctx->r29 = caller_stack;
}

void aero_divide_wide(uint8_t* rdram, recomp_context* ctx) {
    const gpr result = ctx->r4;
    const int64_t value = (int64_t)((uint64_t)(uint32_t)ctx->r6 << 32 | (uint32_t)ctx->r7);
    const int64_t divisor = (int64_t)load_wide(rdram, ADD32(ctx->r29, STACK_ARGUMENT(4)));
    if (divisor == 0) do_break(AERO_ENTRY(aero_divide_s64) + DIVIDE_BY_ZERO_BREAK);
    if (divisor == -1 && value == INT64_MIN) do_break(AERO_ENTRY(aero_divide_s64) + DIVIDE_OVERFLOW_BREAK);
    int64_t quotient = value / divisor;
    int64_t remainder = value % divisor;
    if (quotient < 0 && remainder > 0) {
        ++quotient;
        remainder -= divisor;
    }
    store_wide(rdram, result, (uint64_t)quotient);
    store_wide(rdram, ADD32(result, WIDE_SIZE), (uint64_t)remainder);
    ctx->r2 = result;
}

void aero_divide_words(uint8_t* rdram, recomp_context* ctx) {
    const gpr result = ctx->r4;
    const int32_t value = (int32_t)ctx->r5;
    const int32_t divisor = (int32_t)ctx->r6;
    if (divisor == 0) do_break(AERO_ENTRY(aero_divide_words) + DIVIDE_WORDS_BY_ZERO_BREAK);
    if (divisor == -1 && value == INT32_MIN) do_break(AERO_ENTRY(aero_divide_words) + DIVIDE_WORDS_OVERFLOW_BREAK);
    int32_t quotient = value / divisor;
    int32_t remainder = value % divisor;
    if (quotient < 0 && remainder > 0) {
        ++quotient;
        remainder -= divisor;
    }
    POINTEE_W(result) = quotient;
    MEM_W(WORD_SIZE, result) = remainder;
    ctx->r2 = result;
}

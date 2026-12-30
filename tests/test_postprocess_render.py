"""Run the scene effects passes on a synthetic picture and measure what each one does to it."""
import subprocess
import sys
import tempfile
from pathlib import Path

WIDTH, HEIGHT = 640, 480
SKIPPED = 77
HALO_ROWS = range(84, 100)
HALO_COLUMNS = range(300, 340)


class Picture:
    def __init__(self, path):
        self.data = path.read_bytes()
        if len(self.data) != WIDTH * HEIGHT * 4:
            sys.exit(f"{path.name} has the wrong size")

    def pixel(self, x, y):
        start = (y * WIDTH + x) * 4
        return self.data[start:start + 3]

    def rows(self, first, last):
        return self.data[first * WIDTH * 4:last * WIDTH * 4]

    def energy(self, columns, rows):
        return sum(sum(self.pixel(x, y)) for y in rows for x in columns)

    def sharpest_edge(self, columns, y):
        return max(abs(self.pixel(x + 1, y)[1] - self.pixel(x, y)[1]) for x in columns)

    def mean_luminance(self):
        red, green, blue = (sum(self.data[channel::4]) for channel in range(3))
        return (0.2126 * red + 0.7152 * green + 0.0722 * blue) / (WIDTH * HEIGHT * 255)


def largest_difference(a, b):
    return max(abs(x - y) for x, y in zip(a, b))


def check(condition, message):
    if not condition:
        sys.exit(f"FAIL: {message}")


def main():
    with tempfile.TemporaryDirectory() as directory:
        run = subprocess.run([sys.argv[1], directory])
        if run.returncode == SKIPPED:
            sys.exit(SKIPPED)
        check(run.returncode == 0, "the effects renderer failed")
        pictures = {path.stem: Picture(path) for path in Path(directory).glob("*.rgba")}

    plain = pictures["plain"]
    check(plain.data == pictures["plain_msaa"].data, "the reference pictures differ")

    bloom = pictures["bloom"]
    check(bloom.energy(HALO_COLUMNS, HALO_ROWS) > plain.energy(HALO_COLUMNS, HALO_ROWS) * 1.1,
          "bright signs have no halo")
    check(largest_difference(bloom.rows(400, 480), plain.rows(400, 480)) <= 2, "bloom changed dark scenery")

    blur = pictures["blur"]
    edge, centre = range(4, 60), range(290, 350)
    check(blur.sharpest_edge(edge, 240) < plain.sharpest_edge(edge, 240) * 0.8, "the screen edge is not blurred")
    check(blur.sharpest_edge(centre, 240) >= plain.sharpest_edge(centre, 240) - 2, "the centre is not sharp")

    vignette = pictures["vignette"]
    check(sum(vignette.pixel(2, 2)) < sum(plain.pixel(2, 2)), "the corners are not darker")
    check(largest_difference(vignette.pixel(320, 240), plain.pixel(320, 240)) <= 2, "the vignette reaches the centre")

    for name in ("modern", "modern_msaa", "both_views"):
        check(0.05 <= pictures[name].mean_luminance() <= 0.95, f"{name} is black or washed out")
    check(largest_difference(pictures["modern"].data, pictures["modern_msaa"].data) <= 2,
          "antialiasing changes the look")

    half = HEIGHT // 2
    top, both = pictures["top_view"], pictures["both_views"]
    check(top.rows(half, HEIGHT) == plain.rows(half, HEIGHT), "effects leak into the other view")
    check(top.rows(0, half) == both.rows(0, half), "the second view changes the first")
    check(both.rows(half, HEIGHT) != plain.rows(half, HEIGHT), "the second view has no effects")

    thin = pictures["thin_view"]
    check(largest_difference(thin.pixel(328, 240), plain.pixel(328, 240)) <= 2, "a one-pixel view loses its picture")
    print("postprocess_render: PASS")


if __name__ == "__main__":
    main()

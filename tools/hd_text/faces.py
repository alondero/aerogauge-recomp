"""The two styles the HD typeface comes in."""
from . import rounded, typeface

FACES = {"square": typeface.GLYPHS, "round": rounded.GLYPHS}


def variants(character, face):
    """Return the drawings for a character, borrowing capitals and the square style where one is missing."""
    glyphs = FACES[face]
    return (glyphs.get(character) or glyphs.get(character.upper()) or FACES["square"].get(character)
            or FACES["square"].get(character.upper()) or [])


def fit_strokes(character, width, height, stem, bar):
    """Thin the strokes of a crowded letter so its counters stay open."""
    if character in "Iil!|.:;,'-1/=+_":
        return min(stem, width), min(bar, height)
    stem = min(stem, width * (0.25 if character in "MWmw" else 0.37))
    bar = min(bar, height * (0.25 if character in "aegsBEGPRS23568 9&@" else 0.36))
    return stem, bar

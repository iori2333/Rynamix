"""Draw the default theme's square-ended note parts at logical resolution."""

from PIL import Image


INK = "#071923"
WHITE = "#F4FDFE"
AQUA = "#95EDEF"
GOLD = "#FFDD99"
CORAL = "#FF8596"


def strip(left):
    """The last column meets the stretched body at either end."""
    return {
        "left": left,
        "body": left.crop((left.width - 1, 0, left.width, left.height)),
        "right": left.transpose(Image.Transpose.FLIP_LEFT_RIGHT),
    }


def tap(chord):
    # An isolated end key and a dark timing edge stay legible against bright BGA.
    cap = Image.new("RGBA", (26, 32), INK)
    cap.paste(WHITE if chord else "#65DEE7", (2, 2, 26, 30))
    if not chord:
        cap.paste(AQUA, (2, 6, 26, 14))
    cap.paste(WHITE, (2, 2, 26, 6))
    cap.paste("#45CAD7" if chord else "#209CAA", (2, 25, 26, 30))
    cap.paste(INK, (11, 2, 14, 30))
    cap.paste(AQUA if chord else WHITE, (2, 2, 11, 30))
    if chord:
        cap.paste(INK, (20, 2, 23, 30))
    return strip(cap)


def chain():
    cap = Image.new("RGBA", (16, 18), INK)
    cap.paste("#FA516E", (2, 2, 16, 16))
    cap.paste("#FFDCE1", (2, 5, 16, 10))
    cap.paste(WHITE, (2, 2, 7, 16))
    cap.paste(INK, (7, 2, 10, 16))
    return strip(cap)


def chain_emblem(body):
    # The badge replaces part of the bar. Continue its exact cross-section
    # right up to the badge on both sides, even with the central motif enabled.
    badge = Image.new("RGBA", (60, 42))
    badge.paste(body.resize((60, body.height)), (0, 12))
    badge.paste(INK, (2, 0, 58, 42))
    badge.paste(CORAL, (4, 2, 56, 40))
    badge.paste("#C62949", (7, 5, 53, 37))
    # Facing brackets with a shared link through the openings.
    badge.paste(WHITE, (11, 11, 49, 31))
    badge.paste("#C62949", (16, 16, 44, 26))
    badge.paste("#C62949", (26, 11, 34, 31))
    badge.paste(WHITE, (20, 19, 40, 23))
    return badge


def rail_edge(chord):
    # The fill begins at x=8, half the rail width. Cover that edge.
    edge = Image.new("RGBA", (11, 1), INK)
    edge.paste(WHITE if chord else GOLD, (2, 0, 9, 1))
    if not chord:
        edge.paste("#FFAF42", (6, 0, 9, 1))
    return edge


def rails(chord):
    rail = Image.new("RGBA", (16, 64 if chord else 1))
    edge = rail_edge(False).resize((11, rail.height))
    if chord:
        fade = Image.linear_gradient("L").resize(edge.size).point(lambda level: min(255, level * 2))
        edge = Image.composite(rail_edge(True).resize(edge.size), edge, fade)
    rail.paste(edge, (0, 0))
    return {"left": rail, "right": rail.transpose(Image.Transpose.FLIP_LEFT_RIGHT)}


def hold_head(chord):
    cap = Image.new("RGBA", (30, 40), INK)
    cap.paste(rail_edge(chord).resize((11, 6)), (0, 0))
    cap.paste(WHITE if chord else GOLD, (2, 6, 30, 38))
    cap.paste("#FFB23D", (2, 32, 30, 38))
    cap.paste(WHITE, (2, 6, 30, 10))
    cap.paste("#FFF6DF" if chord else "#FFCB6A", (2, 23, 30, 32))
    cap.paste(INK, (2, 10, 23, 28))
    cap.paste(WHITE if chord else GOLD, (2, 14, 18, 24))
    if chord:
        cap.paste(INK, (8, 14, 12, 24))
    return strip(cap)


def hold_tail():
    cap = Image.new("RGBA", (24, 20), INK)
    cap.paste(GOLD, (2, 2, 24, 14))
    cap.paste(WHITE, (2, 2, 24, 5))
    cap.paste("#FFAF42", (2, 10, 24, 14))
    cap.paste(rail_edge(False).resize((11, 6)), (0, 14))
    return strip(cap)


def pattern(held):
    # Two equal intervals per 180-unit repeat. Keep all four edges tileable.
    if held:
        base, light = "#18DA99", "#B2FFDA"
    else:
        base, light = "#FFAE37", "#FFE5A0"
    tile = Image.new("RGBA", (256, 180), base)
    # Translucent center, stronger tint next to the two rails.
    alpha = Image.new("L", (256, 1))
    alpha.putdata([round(110 + 126 * (x / 127.5 - 1) ** 4) for x in range(256)])
    tile.putalpha(alpha.resize(tile.size))
    for y in (0, 90):
        for inset, offset, opacity in ((64, 24, 152), (80, 35, 200), (96, 46, 255)):
            tile.paste(light + f"{opacity:02x}", (inset, y + offset, 256 - inset, y + offset + 6))
        tile.paste(light, (0, y + 46, 16, y + 52))
        tile.paste(light, (240, y + 46, 256, y + 52))
    return tile


def chord_fill():
    fill = Image.new("RGBA", (1, 90), "#FFF2CF")
    fill.putalpha(Image.linear_gradient("L").resize(fill.size).point(lambda level: level * .58))
    return fill


def note_parts():
    links = chain()
    return {
        "tap": {"normal": tap(False), "chord": tap(True)},
        "chain": {"normal": links, "emblem": chain_emblem(links["body"])},
        "hold": {
            "head": hold_head(False),
            "headChord": hold_head(True),
            "tail": hold_tail(),
            "rails": rails(False),
            "railsChord": rails(True),
            "pattern": {"normal": pattern(False), "holding": pattern(True)},
            "chordFill": chord_fill(),
        },
    }

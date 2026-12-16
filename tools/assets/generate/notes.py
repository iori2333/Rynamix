"""Draw the default theme's square-ended note parts at logical resolution."""

from PIL import Image


INK = "#071923"
WHITE = "#F4FDFE"
AQUA = "#95EDEF"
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
    # The 28px face left of the ink divider is split into equal bands.
    cap = Image.new("RGBA", (26, 32), INK)
    if chord:
        colors = (WHITE, "#D4F8F9", "#B5F2F4", AQUA)
    else:
        colors = (AQUA, "#65DEE7", "#45CAD7", "#209CAA")
    for index, color in enumerate(colors):
        top = 2 + index * 7
        cap.paste(color, (11, top, 26, top + 7))
    cap.paste(rail_edge(chord).resize((11, 28)), (0, 2))
    return strip(cap)


def chain():
    # Three equal 5px stripe bands between the 2px ink edges.
    cap = Image.new("RGBA", (16, 19), INK)
    cap.paste("#FA516E", (2, 2, 16, 7))
    cap.paste("#FFDCE1", (2, 7, 16, 12))
    cap.paste("#FA516E", (2, 12, 16, 17))
    cap.paste(WHITE, (2, 2, 7, 17))
    cap.paste(INK, (7, 2, 10, 17))
    return strip(cap)


def chain_emblem(body):
    # The badge replaces part of the bar. Continue its exact cross-section
    # right up to the badge on both sides, even with the central motif enabled.
    badge = Image.new("RGBA", (60, 42))
    top = (badge.height - body.height) // 2
    badge.paste(body.resize((60, body.height)), (0, top))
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
    edge.paste(WHITE if chord else "#65DEE7", (2, 0, 9, 1))
    if not chord:
        edge.paste("#45CAD7", (6, 0, 9, 1))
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
    # Continue both rails down the sides with the same 28px face as Tap.
    cap = Image.new("RGBA", (30, 30), INK)
    if chord:
        colors = (WHITE, "#D4F8F9", "#B5F2F4", AQUA)
    else:
        colors = (AQUA, "#65DEE7", "#45CAD7", "#209CAA")
    for index, color in enumerate(colors):
        top = index * 7
        cap.paste(color, (11, top, 30, top + 7))
    cap.paste(rail_edge(chord).resize((11, 30)), (0, 0))
    cap.paste(INK, (0, 28, 30, 30))
    return strip(cap)


def hold_tail():
    cap = Image.new("RGBA", (24, 20), INK)
    cap.paste("#65DEE7", (2, 2, 24, 14))
    cap.paste(WHITE, (2, 2, 24, 5))
    cap.paste("#45CAD7", (2, 10, 24, 14))
    cap.paste(rail_edge(False).resize((11, 6)), (0, 14))
    return strip(cap)


def pattern(held):
    # Two equal intervals per 180-unit repeat. Keep all four edges tileable.
    if held:
        base, light = "#129C7C", "#82E8C4"
    else:
        base, light = "#65DEE7", AQUA
    tile = Image.new("RGBA", (256, 180), base)
    # Translucent center, stronger tint next to the two rails.
    alpha = Image.new("L", (256, 1))
    alpha.putdata([round(165 + 85 * (x / 127.5 - 1) ** 4) for x in range(256)])
    tile.putalpha(alpha.resize(tile.size))
    for y in (0, 90):
        tile.paste(light, (96, y + 46, 160, y + 52))
        tile.paste(light, (0, y + 46, 16, y + 52))
        tile.paste(light, (240, y + 46, 256, y + 52))
    return tile


def chord_fill():
    fill = Image.new("RGBA", (1, 90), "#EAFEFF")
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


def prepare_notes(root, definition):
    """Write generated parts to the paths declared by the default theme."""
    from ..theme import check_relative_path

    written = set()

    def write(group, art):
        for key, value in group.items():
            if isinstance(value, dict):
                write(value, art[key])
            elif isinstance(value, str):
                path = root / check_relative_path(value)
                path.parent.mkdir(parents=True, exist_ok=True)
                art[key].save(path)
                written.add(value)

    write(definition, note_parts())
    return written

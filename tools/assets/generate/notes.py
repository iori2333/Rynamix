"""Draw the default theme's sharp, solid-color note parts at logical resolution."""

from PIL import Image


WHITE = "#F4FDFE"
CYAN = "#24C4D8"
CORAL = "#F44B69"
EMERALD = "#1DC48F"

FRAME = 3
KEY_WIDTH = 5
CAP_WIDTH = 16
TAIL_CAP_WIDTH = 10
RAIL_WIDTH = 8


def strip(left):
    """The last column meets the stretched body at either end."""
    return {
        "left": left,
        "body": left.crop((left.width - 1, 0, left.width, left.height)),
        "right": left.transpose(Image.Transpose.FLIP_LEFT_RIGHT),
    }


def framed_bar(height, frame, fill, *, key=True, width=CAP_WIDTH):
    """Draw a right-angled flat bar sharing one frame and end-key language."""
    cap = Image.new("RGBA", (width, height), fill)
    cap.paste(frame, (0, 0, width, FRAME))
    cap.paste(frame, (0, height - FRAME, width, height))
    cap.paste(frame, (0, 0, FRAME, height))
    if key:
        inset = FRAME + 3
        cap.paste(frame, (inset, inset, inset + KEY_WIDTH, height - inset))
    return strip(cap)


def tap(chord):
    return framed_bar(28, CYAN, WHITE) if chord else framed_bar(28, WHITE, CYAN)


def chain():
    return framed_bar(15, WHITE, CORAL)


def chain_emblem(body):
    # The badge replaces part of the bar. Continue its exact cross-section
    # right up to the badge on both sides, even with the central motif enabled.
    badge = Image.new("RGBA", (52, 29), (0, 0, 0, 0))
    top = (badge.height - body.height) // 2
    badge.paste(body.resize((badge.width, body.height)), (0, top))
    badge.paste(WHITE, (3, 0, 49, 29))
    badge.paste(CORAL, (6, 3, 46, 26))
    # Facing right-angled brackets with a shared link through the openings.
    badge.paste(WHITE, (11, 7, 41, 22))
    badge.paste(CORAL, (14, 10, 38, 19))
    badge.paste(CORAL, (22, 7, 30, 22))
    badge.paste(WHITE, (18, 13, 34, 16))
    return badge


def rail_edge(chord):
    # The pattern begins at x = RAIL_WIDTH / 2, tucked cleanly behind the solid rail.
    edge = Image.new("RGBA", (RAIL_WIDTH, 1), WHITE if chord else CYAN)
    edge.paste(CYAN if chord else WHITE, (0, 0, FRAME, 1))
    return edge


def rails(chord):
    rail = rail_edge(False).resize((RAIL_WIDTH, 64 if chord else 1))
    if chord:
        fade = Image.new("L", (1, rail.height))
        fade.putdata([min(255, round(y * 510 / (rail.height - 1))) for y in range(rail.height)])
        rail = Image.composite(rail_edge(True).resize(rail.size), rail, fade.resize(rail.size))
    return {"left": rail, "right": rail.transpose(Image.Transpose.FLIP_LEFT_RIGHT)}


def hold_head(chord):
    return tap(chord)


def hold_tail():
    return framed_bar(16, WHITE, CYAN, key=False, width=TAIL_CAP_WIDTH)


def pattern(held):
    # Two equal intervals per 180-unit repeat, uniform flat alpha, tileable on all edges.
    tile = Image.new("RGBA", (256, 180), EMERALD if held else CYAN)
    for y in (0, 90):
        tile.paste(WHITE, (96, y + 43, 160, y + 47))
        tile.paste(WHITE, (0, y + 43, 14, y + 47))
        tile.paste(WHITE, (242, y + 43, 256, y + 47))
    tile.putalpha(200)
    return tile


def chord_fill():
    fill = Image.new("RGBA", (1, 90), WHITE)
    alpha = Image.new("L", fill.size)
    alpha.putdata([round(y * 255 * .58 / (fill.height - 1)) for y in range(fill.height)])
    fill.putalpha(alpha)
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

"""Generate the default theme's SVG icons procedurally."""

from pathlib import Path

SVG_TEMPLATE = (
    '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">\n'
    "{paths}\n"
    "</svg>\n"
)


def _stroke(d, width, *, cap="round", join="round"):
    attrs = [f'fill="none"', f'stroke="#fff"', f'stroke-width="{width}"']
    if cap:
        attrs.append(f'stroke-linecap="{cap}"')
    if join:
        attrs.append(f'stroke-linejoin="{join}"')
    attrs.append(f'd="{d}"')
    return "  <path " + " ".join(attrs) + "/>"


def _fill(d):
    return f'  <path fill="#fff" d="{d}"/>'


ICONS = {
    "accel": (
        _stroke("m5.5 9.5 6.5 5 6.5-5m-13 6 6.5 5 6.5-5", "2.2"),
        _stroke("M8 4.5v3m4-4.7v5.7m4-4v3", "1.7", join=None),
    ),
    "auto": (
        _stroke(
            "M6.3 7.6h11.4a2.3 2.3 0 0 1 2.3 2.3v6.6a2.3 2.3 0 0 1-2.3 2.3H6.3"
            "A2.3 2.3 0 0 1 4 16.5V9.9a2.3 2.3 0 0 1 2.3-2.3z"
            "M12 4.3v3.3M2 12v2.4m20-2.4v2.4m-11.8 1.8h3.6",
            "1.55",
        ),
        _fill(
            "M9.1 12a.95.95 0 1 1-1.9 0 .95.95 0 0 1 1.9 0z"
            " M16.8 12a.95.95 0 1 1-1.9 0 .95.95 0 0 1 1.9 0z"
            " M13.1 4.2a1.1 1.1 0 1 1-2.2 0 1.1 1.1 0 0 1 2.2 0z"
        ),
    ),
    "back": (
        _stroke("m14.6 4.9-7.1 7.1 7.1 7.1", "1.9"),
    ),
    "background": (
        _stroke(
            "M5 4.8h14a1.8 1.8 0 0 1 1.8 1.8v10.8a1.8 1.8 0 0 1-1.8 1.8H5"
            "a1.8 1.8 0 0 1-1.8-1.8V6.6A1.8 1.8 0 0 1 5 4.8z"
            " M3.6 16.8l5.3-5.1 4.1 3.6 3.1-2.8 4.3 4"
            " M16.9 8.8a1.45 1.45 0 1 1-2.9 0 1.45 1.45 0 0 1 2.9 0z",
            "1.55",
        ),
    ),
    "bleed": (
        _stroke("M12 3c1.7 2.9 6.4 7.3 6.4 11.2a6.4 6.4 0 1 1-12.8 0C5.6 10.3 10.3 5.9 12 3zM9 14.5a3 3 0 0 0 3 3", "1.65"),
    ),
    "character": (
        _stroke("M15.5 7.5a3.5 3.5 0 1 1-7 0 3.5 3.5 0 0 1 7 0zM5 20v-1.5a5 5 0 0 1 5-5h4a5 5 0 0 1 5 5V20z", "1.65"),
    ),
    "chevron-down": (
        _stroke("m4.5 8.2 7.5 7.5 7.5-7.5", "2.3"),
    ),
    "chevron-up": (
        _stroke("m4.5 15.8 7.5-7.5 7.5 7.5", "2.3"),
    ),
    "close": (
        _stroke("m6 6 12 12M18 6 6 18", "1.8"),
    ),
    "forward": (
        _stroke("m9.4 4.9 7.1 7.1-7.1 7.1", "1.9"),
    ),
    "mirror": (
        _stroke("M12 4v2.5m0 4.25v2.5m0 4.25V20M8 6.6 3.8 17H8zM16 6.6 20.2 17H16z", "1.65"),
    ),
    "narrow": (
        _stroke("M4 4v16M20 4v16m-13-8h4m-2.5-2.5L11 12l-2.5 2.5M17 12h-4m2.5-2.5L13 12l2.5 2.5", "1.7"),
    ),
    "pause": (
        _fill(
            "M7.3 3.4h1.6a1 1 0 0 1 1 1v15.2a1 1 0 0 1-1 1H7.3a1 1 0 0 1-1-1V4.4a1 1 0 0 1 1-1z"
            " M15.1 3.4h1.6a1 1 0 0 1 1 1v15.2a1 1 0 0 1-1 1h-1.6a1 1 0 0 1-1-1V4.4a1 1 0 0 1 1-1z"
        ),
    ),
    "play": (
        _fill("M7.1 4a.8.8 0 0 0-1.2.7v14.6a.8.8 0 0 0 1.2.7l12.6-7.3a.8.8 0 0 0 0-1.4z"),
    ),
    "rank": (
        _stroke(
            "M5.64 3.36h12.72L15.84 12.96H8.16z"
            " M5.64 6.24H1.2l2.16 5.4 4.8 1.32"
            " M18.36 6.24h4.44l-2.16 5.4-4.8 1.32"
            " M12 12.96v6.96"
            " M6.84 19.92h10.32",
            "1.68",
            cap=None,
        ),
    ),
    "replay": (
        _stroke("M4 9.3a8.4 8.4 0 1 1 .4 6.5M4 4.3v5.1h5.1", "1.65"),
        _fill("M10.2 8.3a.6.6 0 0 0-.9.5v6.4a.6.6 0 0 0 .9.5l5.2-3.2a.6.6 0 0 0 0-1z"),
    ),
    "retry": (
        _stroke("M4 9.5a8.4 8.4 0 1 1 .4 6.3M4 4.4v5.2h5.2", "1.8"),
    ),
    "settings": (
        _stroke(
            "M9.8 3h4.4l.5 2.3 1.6.9 2.2-.8 2.2 3.8-1.7 1.5v2.6l1.7 1.5-2.2 3.8"
            "-2.2-.8-1.6.9-.5 2.3H9.8l-.5-2.3-1.6-.9-2.2.8-2.2-3.8L5 13.3v-2.6"
            "L3.3 9.2l2.2-3.8 2.2.8 1.6-.9z"
            " M15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0z",
            "1.6",
        ),
    ),
    "songs": (
        _stroke(
            "M3 5.5h9 M3 11h9 M3 16.5h4 M16.5 17.5V3.5l4.5 3"
            " M16.5 17.5a3 3 0 1 1-6 0 3 3 0 1 1 6 0z",
            "1.65",
        ),
    ),
    "sort": (
        _stroke("M3 6h10M3 12h7M3 18h4m7-2 3 3 3-3m-3 3V5", "1.75"),
    ),
}


def render_icon(name):
    if name not in ICONS:
        raise KeyError(f"Unknown default theme icon: {name}")
    return SVG_TEMPLATE.format(paths="\n".join(ICONS[name]))


def prepare_icons(outputs):
    written = set()

    for path in outputs.values():
        path = Path(path)
        if path in written:
            continue
        written.add(path)
        svg = render_icon(path.stem)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(svg, encoding="utf-8", newline="\n")

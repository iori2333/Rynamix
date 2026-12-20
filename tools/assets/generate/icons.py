"""Generate the default theme's SVG icons procedurally."""

import math
from pathlib import Path

SVG_TEMPLATE = (
    '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">\n'
    "{paths}\n"
    "</svg>\n"
)

STROKE_WIDTH = "1.8"


def _stroke(d, width=STROKE_WIDTH, *, cap="butt", join="miter"):
    attrs = ['fill="none"', 'stroke="#fff"', f'stroke-width="{width}"']
    if cap:
        attrs.append(f'stroke-linecap="{cap}"')
    if join:
        attrs.append(f'stroke-linejoin="{join}"')
    attrs.append(f'd="{d}"')
    return "  <path " + " ".join(attrs) + "/>"


def _fill(d):
    return f'  <path fill="#fff" d="{d}"/>'


def _gear_path(cx=12.0, cy=12.0, teeth=8, r_outer=8.4, r_inner=6.5,
               half_tip=0.14, half_root=0.21):
    points = []
    step = 2.0 * math.pi / teeth
    for i in range(teeth):
        a = i * step - math.pi / 2.0
        for da, r in ((-half_root, r_inner), (-half_tip, r_outer),
                      (half_tip, r_outer), (half_root, r_inner)):
            x = cx + math.cos(a + da) * r
            y = cy + math.sin(a + da) * r
            points.append(f"{x:.2f} {y:.2f}")
    return "M" + " L".join(points) + " Z"


_RETRY_RING = "M4.8 9 A7.8 7.8 0 1 1 5.24 15.9 M4.8 4.6 V9 H9.2"

ICONS = {
    "accel": (
        _stroke(
            "M5.5 9.8 L12 14.6 L18.5 9.8"
            " M5.5 14.6 L12 19.4 L18.5 14.6"
            " M8 4.6 V7.6 M12 3.6 V8.6 M16 4.6 V7.6"
        ),
    ),
    "auto": (
        _stroke(
            "M5 8.2 H19 V19 H5 Z"
            " M12 5 V8.2"
            " M3 11.8 V15.4 M21 11.8 V15.4"
            " M9.5 16 H14.5"
        ),
        _fill(
            "M7.8 11.2 H9.7 V13.1 H7.8 Z"
            " M14.3 11.2 H16.2 V13.1 H14.3 Z"
            " M10.9 3.2 H13.1 V5.4 H10.9 Z"
        ),
    ),
    "back": (
        _stroke("M15 5 L8 12 L15 19"),
    ),
    "background": (
        _stroke(
            "M3.8 4.8 H20.2 V19.2 H3.8 Z"
            " M3.8 16.4 L9.2 11 L13.4 15.2 L16.2 12.4 L20.2 16.4"
        ),
        _fill("M14.8 7.5 H17.2 V9.9 H14.8 Z"),
    ),
    "bleed": (
        _stroke(
            "M12 4.2 L16.72 10.84 A5.8 5.8 0 1 1 7.28 10.84 Z"
            " M9.3 14.2 A2.7 2.7 0 0 0 12 16.9"
        ),
    ),
    "character": (
        _stroke(
            "M15.4 7.4 A3.4 3.4 0 1 1 8.6 7.4 A3.4 3.4 0 1 1 15.4 7.4 Z"
            " M4.5 19.6 V17.2 L7.4 14 H16.6 L19.5 17.2 V19.6 Z"
        ),
    ),
    "chevron-down": (
        _stroke("M5 8.5 L12 15.5 L19 8.5"),
    ),
    "chevron-up": (
        _stroke("M5 15.5 L12 8.5 L19 15.5"),
    ),
    "close": (
        _stroke("M5.5 5.5 L18.5 18.5 M18.5 5.5 L5.5 18.5"),
    ),
    "forward": (
        _stroke("M9 5 L16 12 L9 19"),
    ),
    "mirror": (
        _stroke(
            "M12 4.5 V7.5 M12 10.5 V13.5 M12 16.5 V19.5"
            " M9.2 7.5 L3.6 17.5 H9.2 Z"
            " M14.8 7.5 L20.4 17.5 H14.8 Z"
        ),
    ),
    "narrow": (
        _stroke(
            "M3.5 4.2 V19.8 M20.5 4.2 V19.8"
            " M5.8 12 H10 M7.5 9.2 L10.3 12 L7.5 14.8"
            " M18.2 12 H14 M16.5 9.2 L13.7 12 L16.5 14.8"
        ),
    ),
    "pause": (
        _stroke("M5.8 4.5 H9.8 V19.5 H5.8 Z M14.2 4.5 H18.2 V19.5 H14.2 Z"),
    ),
    "play": (
        _stroke("M6.5 4.5 L18.5 12 L6.5 19.5 Z"),
    ),
    "rank": (
        _stroke(
            "M6.5 4.2 H17.5 L15.5 12.8 H8.5 Z"
            " M6.5 6.4 H3.6 L4.8 11.2 L8.5 12.4"
            " M17.5 6.4 H20.4 L19.2 11.2 L15.5 12.4"
            " M12 12.8 V19.4 M7.2 19.4 H16.8"
        ),
    ),
    "replay": (
        _stroke(_RETRY_RING),
        _fill("M10.4 8.7 L15.9 12 L10.4 15.3 Z"),
    ),
    "retry": (
        _stroke(_RETRY_RING),
    ),
    "settings": (
        _stroke(
            _gear_path()
            + " M14.8 12 A2.8 2.8 0 1 1 9.2 12 A2.8 2.8 0 1 1 14.8 12 Z"
        ),
    ),
    "songs": (
        _stroke(
            "M3.8 6 H11.5 M3.8 11.2 H11.5 M3.8 16.4 H8.5"
            " M16.4 17 V4.8 L20.4 7.2"
            " M16.4 17 A2.6 2.6 0 1 1 11.2 17 A2.6 2.6 0 1 1 16.4 17 Z"
        ),
    ),
    "sort": (
        _stroke(
            "M3.8 6 H12.8 M3.8 12 H10.2 M3.8 18 H7.6"
            " M17.2 5 V17.6 M14 14.6 L17.2 17.8 L20.4 14.6"
        ),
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

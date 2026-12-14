"""Draw the default theme's square hit particles."""

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def _normalized(image):
    alpha = np.asarray(image, dtype=np.float32) / 255
    peak = alpha.max()
    return alpha / peak if peak > 0 else alpha


def square_texture():
    size = 64
    scale = 4

    def layer(half, blur, weight):
        image = Image.new("L", (size * scale, size * scale), 0)
        draw = ImageDraw.Draw(image)
        center = size * scale / 2
        extent = half * scale
        draw.rectangle((center - extent, center - extent, center + extent - 1,
                        center + extent - 1), fill=255)
        image = image.resize((size, size), Image.LANCZOS)
        image = image.filter(ImageFilter.GaussianBlur(blur))
        return _normalized(image) * weight

    alpha = layer(15.0, 3.3, .58) + layer(22.0, 7.0, .34) + layer(7.5, 1.6, .16)
    alpha = np.clip(alpha / alpha.max(), 0, 1) ** .9
    rgba = np.zeros((size, size, 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.rint(alpha * 255).astype(np.uint8)
    return Image.fromarray(rgba, "RGBA")


TEXTURES = {"square": square_texture}


def hit_texture(name):
    try:
        return TEXTURES[name]()
    except KeyError as error:
        raise ValueError(f"Unknown hit particle texture: {name}") from error


def prepare_hit(source, outputs):
    import json

    from animations import write_definition
    from pack import check_relative_path

    textures = {}
    for kind, path in outputs.items():
        data = json.loads((source / f"{kind}.json").read_bytes())
        for relative in data["textures"].values():
            target = path.parent / check_relative_path(relative)
            if target not in textures:
                textures[target] = hit_texture(target.stem)
            target.parent.mkdir(parents=True, exist_ok=True)
            textures[target].save(target)
        write_definition(path, data)

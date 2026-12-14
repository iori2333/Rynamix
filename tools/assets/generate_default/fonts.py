"""Prepare the default theme's open-source Orbitron and Noto Sans SC fonts."""

import shutil

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

from generate_default.font_sources import font_source

LICENSES = ("OFL-Orbitron.txt", "OFL-NotoSansSC.txt")


def _orbitron_semibold():
    font = TTFont(font_source("Orbitron-Variable.ttf"), recalcTimestamp=False)
    instantiateVariableFont(font, {"wght": 600}, inplace=True, updateFontNames=True)
    # Orbitron omits U+005E; expose its circumflex glyph so ASCII is complete.
    for table in font["cmap"].tables:
        if table.isUnicode() and 0x5E not in table.cmap:
            table.cmap[0x5E] = "circumflex"
    if "DSIG" in font:
        del font["DSIG"]
    return font


def write_orbitron_semibold(target):
    font = _orbitron_semibold()
    options = subset.Options()
    options.layout_features = ["*"]
    options.name_IDs = ["*"]
    options.name_languages = ["*"]
    options.notdef_outline = True
    subsetter = subset.Subsetter(options=options)
    subsetter.populate(unicodes=list(range(0x20, 0x7F)))
    subsetter.subset(font)
    font.save(target)


def prepare_fonts(outputs):
    if title := outputs.get("title"):
        title.parent.mkdir(parents=True, exist_ok=True)
        write_orbitron_semibold(title)
    if text := outputs.get("text"):
        text.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(font_source("NotoSansSC-Medium.otf"), text)
    for directory in {path.parent for path in outputs.values()}:
        directory.mkdir(parents=True, exist_ok=True)
        for license in LICENSES:
            shutil.copyfile(font_source(license), directory / license)

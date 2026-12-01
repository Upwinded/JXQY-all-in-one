"""Append missing TrueType glyphs from contours already present in the font.

Requires fontTools. The manifest fixes the source hash, donor contours and metrics.
"""

import argparse
import hashlib
import json
from pathlib import Path

from fontTools.pens.recordingPen import RecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont


def build_supplement(source: Path, destination: Path, manifest_path: Path) -> dict:
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if hashlib.sha256(source.read_bytes()).hexdigest() != manifest["input_sha256"]:
        raise ValueError("Source font does not match the reviewed donor font")
    font = TTFont(source, recalcTimestamp=False, recalcBBoxes=False)
    if font["head"].unitsPerEm != manifest["units_per_em"]:
        raise ValueError("Unexpected source font unitsPerEm")
    cmap = font.getBestCmap()
    glyph_set = font.getGlyphSet()
    glyph_order = list(font.getGlyphOrder())
    added = []
    for definition in manifest["glyphs"]:
        character = definition["character"]
        glyph_name = definition["glyph_name"]
        if len(character) != 1 or ord(character) in cmap or glyph_name in glyph_order:
            raise ValueError("The requested glyph already exists or is not one character")
        pen = TTGlyphPen(glyph_set)
        for component in definition["components"]:
            scale_x, scale_y = component.get("scale", [1, 1])
            translation_x, translation_y = component.get("translation", [0, 0])
            component_pen = TransformPen(pen, (scale_x, 0, 0, scale_y, translation_x, translation_y))
            donor = RecordingPen()
            glyph_set[cmap[ord(component["source"])]].draw(donor)
            contours = []
            contour = []
            for operation in donor.value:
                contour.append(operation)
                if operation[0] in ("closePath", "endPath"):
                    contours.append(contour)
                    contour = []
            if contour:
                raise ValueError("Donor contains an unclosed contour or component")
            for index in component["contours"]:
                for operation, arguments in contours[index]:
                    getattr(component_pen, operation)(*arguments)
        # Preserve the existing font's stored bounds; recalculate only the new glyph.
        glyph = pen.glyph()
        glyph.recalcBounds(font["glyf"])
        font["maxp"].maxPoints = max(font["maxp"].maxPoints, len(glyph.coordinates))
        font["maxp"].maxContours = max(font["maxp"].maxContours, glyph.numberOfContours)
        font["glyf"][glyph_name] = glyph
        font["hmtx"].metrics[glyph_name] = font["hmtx"].metrics[cmap[ord(definition["horizontal_metrics_from"])]]
        if "vmtx" in font:
            font["vmtx"].metrics[glyph_name] = font["vmtx"].metrics[cmap[ord(definition["vertical_metrics_from"])]]
        glyph_order.append(glyph_name)
        for table in font["cmap"].tables:
            if table.isUnicode():
                table.cmap[ord(character)] = glyph_name
        added.append({"character": character, "glyph_name": glyph_name})
    font.setGlyphOrder(glyph_order)
    for entry in font["name"].names:
        if entry.nameID == 5:
            entry.string = (entry.toUnicode() + "; " + manifest["version_suffix"]).encode(entry.getEncoding())
    destination.parent.mkdir(parents=True, exist_ok=True)
    font.save(destination, reorderTables=False)
    font.close()
    return {"added": added, "sha256": hashlib.sha256(destination.read_bytes()).hexdigest(),
            "size": destination.stat().st_size}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("manifest", type=Path)
    arguments = parser.parse_args()
    print(json.dumps(build_supplement(arguments.source, arguments.destination, arguments.manifest), ensure_ascii=True))


if __name__ == "__main__":
    main()

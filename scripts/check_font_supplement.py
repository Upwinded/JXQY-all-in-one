"""Check a supplement against existing outlines, stored bounds, metrics and maps."""

import argparse
import hashlib
import json
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.ttLib.sfnt import calcChecksum
from fontTools.misc.roundTools import otRound
from fontTools.pens.areaPen import AreaPen
from fontTools.pens.pointInsidePen import PointInsidePen
from fontTools.pens.recordingPen import RecordingPen


def enclosed_contour_parents(font: TTFont, character: str) -> dict:
    glyph_set = font.getGlyphSet()
    pen = RecordingPen()
    glyph_set[font.getBestCmap()[ord(character)]].draw(pen)
    contours = []
    contour = []
    for operation in pen.value:
        contour.append(operation)
        if operation[0] in ("closePath", "endPath"):
            contours.append(contour)
            contour = []
    areas = []
    centers = []
    for contour in contours:
        area_pen = AreaPen(glyph_set)
        points = []
        for operation, arguments in contour:
            getattr(area_pen, operation)(*arguments)
            points.extend(point for point in arguments if point is not None)
        areas.append(area_pen.value)
        centers.append(((min(x for x, y in points) + max(x for x, y in points)) / 2,
                        (min(y for x, y in points) + max(y for x, y in points)) / 2))
    outside_sign = 1 if areas[max(range(len(areas)), key=lambda index: abs(areas[index]))] > 0 else -1
    parents = {}
    for index, area in enumerate(areas):
        if area * outside_sign >= 0:
            continue
        candidates = []
        for parent, contour in enumerate(contours):
            if areas[parent] * outside_sign <= 0:
                continue
            inside_pen = PointInsidePen(glyph_set, centers[index])
            for operation, arguments in contour:
                getattr(inside_pen, operation)(*arguments)
            if inside_pen.getResult():
                candidates.append(parent)
        if candidates:
            parents[index] = min(candidates, key=lambda candidate: abs(areas[candidate]))
    return parents


def glyph_record(font: TTFont, name: str) -> tuple:
    glyph = font["glyf"][name]
    coordinates, ends, flags = glyph.getCoordinates(font["glyf"])
    program = glyph.program.getBytecode() if hasattr(glyph, "program") else b""
    bounds = tuple(getattr(glyph, key, None) for key in ("xMin", "yMin", "xMax", "yMax"))
    return tuple(map(tuple, coordinates)), tuple(ends), bytes(flags), program, bounds


def check_supplement(baseline: Path, updated: Path, default: Path,
                     manifest: Path, text_changes: Path) -> dict:
    original = TTFont(baseline, recalcTimestamp=False, checkChecksums=2)
    completed = TTFont(updated, recalcTimestamp=False, checkChecksums=2)
    fallback = TTFont(default, recalcTimestamp=False, checkChecksums=2)
    supplement = json.loads(manifest.read_text(encoding="utf-8"))
    definitions = supplement["glyphs"]
    source_contour_groups = supplement.get("source_contour_groups", [])
    new_names = [item["glyph_name"] for item in definitions]
    original_order = original.getGlyphOrder()
    assert completed.getGlyphOrder() == original_order + new_names
    assert completed["maxp"].numGlyphs == len(original_order) + len(new_names)
    for name in original_order:
        assert glyph_record(original, name) == glyph_record(completed, name), name
        assert original["hmtx"].metrics[name] == completed["hmtx"].metrics[name], name
        if "vmtx" in original:
            assert original["vmtx"].metrics[name] == completed["vmtx"].metrics[name], name
    contour_parents = {}
    component_count = 0
    complete_component_checks = 0
    for definition in definitions:
        expected_coordinates = []
        expected_contour_ends = []
        for component in definition["components"]:
            source = component["source"]
            if source not in contour_parents:
                contour_parents[source] = enclosed_contour_parents(original, source)
            selected_contours = set(component["contours"])
            for enclosed, parent in contour_parents[source].items():
                assert (enclosed in selected_contours) == (parent in selected_contours), (
                    definition["character"], source, "incomplete enclosed contour group", enclosed, parent)
            for group in source_contour_groups:
                if group["source"] != source:
                    continue
                required_contours = set(group["contours"])
                if selected_contours & required_contours:
                    assert required_contours <= selected_contours, (
                        definition["character"], source, group["component"],
                        "incomplete source component", sorted(required_contours - selected_contours))
                    complete_component_checks += 1
            component_count += 1
            donor = original["glyf"][original.getBestCmap()[ord(component["source"])]]
            scale_x, scale_y = component.get("scale", [1, 1])
            translation_x, translation_y = component.get("translation", [0, 0])
            for index in component["contours"]:
                start = donor.endPtsOfContours[index - 1] + 1 if index else 0
                end = donor.endPtsOfContours[index] + 1
                expected_coordinates.extend((otRound(x * scale_x + translation_x),
                                             otRound(y * scale_y + translation_y))
                                            for x, y in donor.coordinates[start:end])
                expected_contour_ends.append(len(expected_coordinates) - 1)
        name = definition["glyph_name"]
        glyph = completed["glyf"][name]
        assert tuple(map(tuple, glyph.coordinates)) == tuple(expected_coordinates), name
        assert glyph.endPtsOfContours == expected_contour_ends, name
        assert completed["hmtx"].metrics[name] == original["hmtx"].metrics[
            original.getBestCmap()[ord(definition["horizontal_metrics_from"])]], name
        if "vmtx" in original:
            assert completed["vmtx"].metrics[name] == original["vmtx"].metrics[
                original.getBestCmap()[ord(definition["vertical_metrics_from"])]], name
    for attribute, values in (
        ("maxPoints", [len(completed["glyf"][name].coordinates) for name in new_names]),
        ("maxContours", [completed["glyf"][name].numberOfContours for name in new_names]),
    ):
        assert getattr(completed["maxp"], attribute) == max(getattr(original["maxp"], attribute), *values), attribute
    expected_cmap = dict(original.getBestCmap())
    expected_cmap.update({ord(item["character"]): item["glyph_name"] for item in definitions})
    assert completed.getBestCmap() == expected_cmap
    assert len(completed["cmap"].tables) == len(original["cmap"].tables)
    for previous, current in zip(original["cmap"].tables, completed["cmap"].tables):
        assert (previous.platformID, previous.platEncID, previous.format) == (current.platformID, current.platEncID, current.format)
        expected = dict(previous.cmap)
        if previous.isUnicode():
            expected.update({ord(item["character"]): item["glyph_name"] for item in definitions})
        assert current.cmap == expected
    assert original["head"].unitsPerEm == completed["head"].unitsPerEm
    assert original["head"].created == completed["head"].created
    assert original["head"].modified == completed["head"].modified
    for key in ("flags", "xMin", "yMin", "xMax", "yMax"):
        assert getattr(original["head"], key) == getattr(completed["head"], key), key
    for key in ("ascent", "descent", "lineGap"):
        assert getattr(original["hhea"], key) == getattr(completed["hhea"], key), key
    unchanged_tables = []
    for tag in ("OS/2", "GSUB", "prep"):
        if tag in original:
            assert original.getTableData(tag) == completed.getTableData(tag), tag
            unchanged_tables.append(tag)
    original_names = {(entry.platformID, entry.platEncID, entry.langID, entry.nameID): entry.string
                      for entry in original["name"].names if entry.nameID != 5}
    completed_names = {(entry.platformID, entry.platEncID, entry.langID, entry.nameID): entry.string
                       for entry in completed["name"].names if entry.nameID != 5}
    assert original_names == completed_names
    assert calcChecksum(updated.read_bytes()) == 0xB1B0AFBA
    changes = json.loads(text_changes.read_text(encoding="utf-8"))
    characters = sorted({character for row in changes["changes"] for item in row["replacements"]
                         for character in item["after"] if "\u3400" <= character <= "\u9fff"})
    coverage = []
    for character in characters:
        previous = ord(character) in original.getBestCmap()
        current = ord(character) in completed.getBestCmap()
        default_present = ord(character) in fallback.getBestCmap()
        assert current and default_present, character
        coverage.append({"character": character, "codepoint": f"U+{ord(character):04X}",
                         "classic_before": previous, "classic_after": current, "default": default_present})
    supplemented_coverage = []
    for definition in definitions:
        character = definition["character"]
        current = ord(character) in completed.getBestCmap()
        default_present = ord(character) in fallback.getBestCmap()
        assert current and default_present, character
        supplemented_coverage.append({"character": character, "codepoint": f"U+{ord(character):04X}",
                                     "classic_before": ord(character) in original.getBestCmap(),
                                     "classic_after": current, "default": default_present})
    result = {"status": "passed", "existing_glyphs_unchanged": len(original_order),
              "new_glyph_component_checks": len(definitions),
              "component_contour_group_checks": component_count,
              "complete_source_component_checks": complete_component_checks,
              "new_glyphs": definitions, "unicode_mappings_before": len(original.getBestCmap()),
              "unicode_mappings_after": len(completed.getBestCmap()),
              "unchanged_tables": unchanged_tables, "existing_names_and_license_metadata_unchanged": True,
              "checksum_valid": True, "corrected_character_coverage": coverage,
              "supplemented_character_coverage": supplemented_coverage,
              "baseline_sha256": hashlib.sha256(baseline.read_bytes()).hexdigest(),
              "completed_sha256": hashlib.sha256(updated.read_bytes()).hexdigest(),
              "default_sha256": hashlib.sha256(default.read_bytes()).hexdigest()}
    original.close()
    completed.close()
    fallback.close()
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("baseline", "updated", "default", "manifest", "text_changes", "output"):
        parser.add_argument(name, type=Path)
    arguments = parser.parse_args()
    result = check_supplement(arguments.baseline, arguments.updated, arguments.default,
                              arguments.manifest, arguments.text_changes)
    arguments.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items()
                      if key not in ("corrected_character_coverage", "new_glyphs")}, ensure_ascii=True))


if __name__ == "__main__":
    main()

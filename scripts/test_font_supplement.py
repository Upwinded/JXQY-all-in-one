"""Verify a completed font and reject incomplete parts in its build manifest."""

import argparse
import copy
import json
from pathlib import Path
import tempfile
import unittest

from fontTools.ttLib import TTFont

from build_font_supplement import build_supplement
from check_font_supplement import check_supplement


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("baseline", "updated", "default", "manifest", "text_changes", "output"):
        parser.add_argument(name, type=Path)
    arguments = parser.parse_args()
    definitions = json.loads(arguments.manifest.read_text(encoding="utf-8"))

    with tempfile.TemporaryDirectory(prefix="jxqy-font-check-") as folder:
        directory = Path(folder)

        def check(font, manifest=arguments.manifest):
            return check_supplement(arguments.baseline, font, arguments.default,
                                    manifest, arguments.text_changes)

        class FontSupplementTests(unittest.TestCase):
            def test_reproducible_build(self):
                font = directory / "reproduced.ttf"
                build_supplement(arguments.baseline, font, arguments.manifest)
                self.assertEqual(font.read_bytes(), arguments.updated.read_bytes())

            def test_existing_outlines_and_completed_characters(self):
                self.assertEqual(check(arguments.updated)["status"], "passed")

            def test_missing_half_of_non_component(self):
                for character in "琲騑":
                    with self.subTest(character=character):
                        manifest = copy.deepcopy(definitions)
                        target = next(row for row in manifest["glyphs"] if row["character"] == character)
                        component = next(part for part in target["components"] if part["source"] == "排")
                        component["contours"].remove(2)
                        path = directory / f"missing-half-{ord(character):04x}.json"
                        path.write_text(json.dumps(manifest, ensure_ascii=False), encoding="utf-8")
                        font = path.with_suffix(".ttf")
                        build_supplement(arguments.baseline, font, path)
                        with self.assertRaisesRegex(AssertionError, "incomplete source component") as error:
                            check(font, path)
                        self.assertIn(character, str(error.exception))

            def test_missing_enclosed_space(self):
                manifest = copy.deepcopy(definitions)
                target = next(row for row in manifest["glyphs"] if row["character"] == "瓃")
                component = next(part for part in target["components"] if part["source"] == "儡")
                component["contours"].remove(10)
                path = directory / "missing-enclosed-space.json"
                path.write_text(json.dumps(manifest, ensure_ascii=False), encoding="utf-8")
                font = path.with_suffix(".ttf")
                build_supplement(arguments.baseline, font, path)
                with self.assertRaisesRegex(AssertionError, "incomplete enclosed contour group"):
                    check(font, path)

            def test_changed_existing_bounds(self):
                font = TTFont(arguments.updated, recalcTimestamp=False, recalcBBoxes=False)
                name = font.getBestCmap()[ord("像")]
                font["glyf"][name].xMin += 1
                path = directory / "changed-existing-bounds.ttf"
                font.save(path, reorderTables=False)
                font.close()
                with self.assertRaisesRegex(AssertionError, name):
                    check(path)

        suite = unittest.defaultTestLoader.loadTestsFromTestCase(FontSupplementTests)
        result = unittest.TextTestRunner(verbosity=2).run(suite)
        arguments.output.write_text(json.dumps({
            "status": "passed" if result.wasSuccessful() else "failed",
            "tests": result.testsRun,
            "failures": len(result.failures),
            "errors": len(result.errors),
            "negative_fixtures": ["琲 missing 非 left half", "騑 missing 非 left half",
                                  "瓃 missing enclosed space", "像 changed existing bounds"],
        }, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        if not result.wasSuccessful():
            raise SystemExit(1)


if __name__ == "__main__":
    main()

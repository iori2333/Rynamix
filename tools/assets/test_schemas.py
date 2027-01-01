"""Validate Rynamix JSON Schemas (v1) and repo resource JSON files."""

import json
import math
from pathlib import Path
import re
import unittest

REPOSITORY = Path(__file__).resolve().parents[2]
SCHEMA_DIR = REPOSITORY / "schemas/v1"
DRAFT_2020_12 = "https://json-schema.org/draft/2020-12/schema"


def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def _is_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def _matches_type(value, expected):
    if expected == "object":
        return isinstance(value, dict)
    if expected == "array":
        return isinstance(value, list)
    if expected == "string":
        return isinstance(value, str)
    if expected == "integer":
        return _is_int(value)
    if expected == "number":
        return _is_number(value)
    if expected == "boolean":
        return isinstance(value, bool)
    if expected == "null":
        return value is None
    raise AssertionError(f"Unsupported schema type: {expected}")


def _json_equal(left, right):
    if type(left) is bool or type(right) is bool:
        return type(left) is type(right) and left == right
    if _is_number(left) and _is_number(right):
        return left == right
    if type(left) is not type(right):
        return False
    if isinstance(left, list):
        return len(left) == len(right) and all(_json_equal(a, b) for a, b in zip(left, right))
    if isinstance(left, dict):
        return left.keys() == right.keys() and all(_json_equal(left[k], right[k]) for k in left)
    return left == right


def _merge_patch(base, patch):
    if not isinstance(patch, dict):
        return patch
    result = dict(base) if isinstance(base, dict) else {}
    for key, value in patch.items():
        if value is None:
            result.pop(key, None)
        else:
            result[key] = _merge_patch(result.get(key), value)
    return result


def resolve_animation_json(path):
    """Mirror C++ readAnimationJson() _base RFC 7396 merge patch resolution."""
    path = Path(path)
    chain = []
    seen = set()
    current = path
    while True:
        resolved = current.resolve()
        if resolved in seen or len(chain) >= 16:
            raise ValueError(f"Cyclic or too deep _base chain: {path}")
        seen.add(resolved)
        data = json.loads(current.read_text(encoding="utf-8"))
        if "_base" not in data:
            merged = data
            for patch in reversed(chain):
                merged = _merge_patch(merged, patch)
            return merged
        base = data.pop("_base")
        chain.append(data)
        current = current.parent / base


class SchemaValidator:
    """Zero-dependency validator for the Draft 2020-12 subset used in schemas/v1/."""

    def __init__(self, schema_dir=SCHEMA_DIR):
        self.schema_dir = Path(schema_dir)
        self.schemas = {
            path.name: json.loads(path.read_text(encoding="utf-8"))
            for path in sorted(self.schema_dir.glob("*.schema.json"))
        }

    def resolve_ref(self, current_file, ref):
        if "#" in ref:
            file_part, pointer = ref.split("#", 1)
        else:
            file_part, pointer = ref, ""
        target_file = file_part or current_file
        if target_file not in self.schemas:
            raise KeyError(f"Unknown schema reference file: {ref} (from {current_file})")
        node = self.schemas[target_file]
        if pointer:
            if not pointer.startswith("/"):
                raise ValueError(f"Unsupported JSON Pointer: {ref}")
            for token in pointer[1:].split("/"):
                token = token.replace("~1", "/").replace("~0", "~")
                node = node[token]
        return target_file, node

    def validate(self, instance, schema_name):
        errors = []
        self._check(instance, schema_name, self.schemas[schema_name], "$", errors)
        return errors

    def _check(self, value, current_file, schema, path, errors):
        """Validate value against schema; return set of evaluated object property keys."""
        evaluated = set()
        if isinstance(schema, bool):
            if not schema:
                errors.append(f"{path}: disallowed by false schema")
            return evaluated

        if "$ref" in schema:
            ref_file, ref_schema = self.resolve_ref(current_file, schema["$ref"])
            evaluated |= self._check(value, ref_file, ref_schema, path, errors)

        if "type" in schema:
            expected = schema["type"]
            types = expected if isinstance(expected, list) else [expected]
            if not any(_matches_type(value, item) for item in types):
                errors.append(f"{path}: expected type {expected}, got {type(value).__name__}")
                return evaluated

        if "const" in schema and not _json_equal(value, schema["const"]):
            errors.append(f"{path}: expected const {schema['const']!r}, got {value!r}")

        if "enum" in schema and not any(_json_equal(value, item) for item in schema["enum"]):
            errors.append(f"{path}: value {value!r} not in enum {schema['enum']!r}")

        if isinstance(value, str):
            if "minLength" in schema and len(value) < schema["minLength"]:
                errors.append(f"{path}: string shorter than {schema['minLength']}")
            if "maxLength" in schema and len(value) > schema["maxLength"]:
                errors.append(f"{path}: string longer than {schema['maxLength']}")
            if "pattern" in schema and re.search(schema["pattern"], value) is None:
                errors.append(f"{path}: {value!r} does not match pattern {schema['pattern']!r}")

        if _is_number(value):
            if "minimum" in schema and value < schema["minimum"]:
                errors.append(f"{path}: {value} < minimum {schema['minimum']}")
            if "maximum" in schema and value > schema["maximum"]:
                errors.append(f"{path}: {value} > maximum {schema['maximum']}")
            if "exclusiveMinimum" in schema and value <= schema["exclusiveMinimum"]:
                errors.append(f"{path}: {value} <= exclusiveMinimum {schema['exclusiveMinimum']}")
            if "exclusiveMaximum" in schema and value >= schema["exclusiveMaximum"]:
                errors.append(f"{path}: {value} >= exclusiveMaximum {schema['exclusiveMaximum']}")
            if "multipleOf" in schema:
                divisor = schema["multipleOf"]
                if _is_int(value) and _is_int(divisor):
                    ok = value % divisor == 0
                else:
                    quotient = value / divisor
                    ok = math.isclose(quotient, round(quotient), rel_tol=1e-9, abs_tol=1e-9)
                if not ok:
                    errors.append(f"{path}: {value} is not a multiple of {divisor}")

        if isinstance(value, list):
            if "minItems" in schema and len(value) < schema["minItems"]:
                errors.append(f"{path}: array length {len(value)} < minItems {schema['minItems']}")
            if "maxItems" in schema and len(value) > schema["maxItems"]:
                errors.append(f"{path}: array length {len(value)} > maxItems {schema['maxItems']}")
            if schema.get("uniqueItems"):
                for idx, item in enumerate(value):
                    if any(_json_equal(item, other) for other in value[:idx]):
                        errors.append(f"{path}[{idx}]: duplicate item in uniqueItems array")
                        break
            prefix_items = schema.get("prefixItems", ())
            for idx, subschema in enumerate(prefix_items):
                if idx < len(value):
                    self._check(value[idx], current_file, subschema, f"{path}[{idx}]", errors)
            if "items" in schema:
                start = len(prefix_items)
                for idx in range(start, len(value)):
                    self._check(value[idx], current_file, schema["items"], f"{path}[{idx}]", errors)

        if "allOf" in schema:
            for subschema in schema["allOf"]:
                sub_errors = []
                sub_eval = self._check(value, current_file, subschema, path, sub_errors)
                errors.extend(sub_errors)
                if not sub_errors:
                    evaluated |= sub_eval

        if "if" in schema:
            cond_errors = []
            cond_eval = self._check(value, current_file, schema["if"], path, cond_errors)
            if not cond_errors:
                evaluated |= cond_eval
                branch = "then"
            else:
                branch = "else"
            if branch in schema:
                branch_errors = []
                branch_eval = self._check(value, current_file, schema[branch], path, branch_errors)
                errors.extend(branch_errors)
                if not branch_errors:
                    evaluated |= branch_eval

        if "anyOf" in schema:
            branch_errors = []
            matched = False
            for subschema in schema["anyOf"]:
                sub_errors = []
                sub_eval = self._check(value, current_file, subschema, path, sub_errors)
                if not sub_errors:
                    matched = True
                    evaluated |= sub_eval
                else:
                    branch_errors.append(sub_errors)
            if not matched:
                errors.append(f"{path}: failed all anyOf branches ({branch_errors[0][:2]})")

        if "oneOf" in schema:
            matches = 0
            matched_eval = set()
            first_failure = None
            for subschema in schema["oneOf"]:
                sub_errors = []
                sub_eval = self._check(value, current_file, subschema, path, sub_errors)
                if not sub_errors:
                    matches += 1
                    matched_eval = sub_eval
                elif first_failure is None:
                    first_failure = sub_errors
            if matches == 1:
                evaluated |= matched_eval
            else:
                detail = f" ({first_failure[:2]})" if matches == 0 and first_failure else ""
                errors.append(f"{path}: expected exactly 1 oneOf match, got {matches}{detail}")

        if isinstance(value, dict):
            if "minProperties" in schema and len(value) < schema["minProperties"]:
                errors.append(f"{path}: object has {len(value)} properties < {schema['minProperties']}")
            if "maxProperties" in schema and len(value) > schema["maxProperties"]:
                errors.append(f"{path}: object has {len(value)} properties > {schema['maxProperties']}")
            for key in schema.get("required", ()):
                if key not in value:
                    errors.append(f"{path}: missing required property {key!r}")
            props = schema.get("properties", {})
            has_additional = "additionalProperties" in schema
            additional = schema.get("additionalProperties", True)
            for key, child in value.items():
                child_path = f"{path}.{key}"
                if key in props:
                    evaluated.add(key)
                    self._check(child, current_file, props[key], child_path, errors)
                elif has_additional:
                    if additional is False:
                        errors.append(f"{child_path}: unexpected property")
                    elif additional is True:
                        evaluated.add(key)
                    elif isinstance(additional, dict):
                        evaluated.add(key)
                        self._check(child, current_file, additional, child_path, errors)

            if "unevaluatedProperties" in schema:
                uneval = schema["unevaluatedProperties"]
                for key, child in value.items():
                    if key in evaluated:
                        continue
                    child_path = f"{path}.{key}"
                    if uneval is False:
                        errors.append(f"{child_path}: unevaluated property")
                    elif uneval is True:
                        evaluated.add(key)
                    elif isinstance(uneval, dict):
                        evaluated.add(key)
                        self._check(child, current_file, uneval, child_path, errors)

        return evaluated


class SchemaValidationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.validator = SchemaValidator()

    def assertValid(self, data, schema_name, label=""):
        errors = self.validator.validate(data, schema_name)
        self.assertEqual(errors, [], f"{label or schema_name}: {errors}")

    def assertInvalid(self, data, schema_name, label=""):
        errors = self.validator.validate(data, schema_name)
        self.assertTrue(errors, f"Expected validation failure for {label or schema_name}")

    def test_schema_files_are_well_formed_and_refs_resolve(self):
        expected = {
            "animation.schema.json",
            "chart.schema.json",
            "common.schema.json",
            "decoration.schema.json",
            "package.schema.json",
            "packages-index.schema.json",
            "rank.schema.json",
            "resources.schema.json",
            "song.schema.json",
            "theme.schema.json",
            "tutorial.schema.json",
        }
        self.assertEqual(set(self.validator.schemas), expected)

        def walk_refs(filename, node):
            if isinstance(node, dict):
                if "$ref" in node:
                    self.validator.resolve_ref(filename, node["$ref"])
                for child in node.values():
                    walk_refs(filename, child)
            elif isinstance(node, list):
                for child in node:
                    walk_refs(filename, child)

        for name, schema in self.validator.schemas.items():
            self.assertEqual(schema.get("$schema"), DRAFT_2020_12, name)
            self.assertEqual(schema.get("$id"), f"https://rynamix.dev/schemas/v1/{name}", name)
            walk_refs(name, schema)

    def test_repo_resource_files_validate(self):
        self.assertValid(
            json.loads((REPOSITORY / "packages/rdnx/resources.json").read_text(encoding="utf-8")),
            "resources.schema.json",
            "packages/rdnx/resources.json",
        )
        self.assertValid(
            json.loads((REPOSITORY / "tools/assets/generate/theme.json").read_text(encoding="utf-8")),
            "theme.schema.json",
            "tools/assets/generate/theme.json",
        )
        for group in ("flash", "hit"):
            for path in sorted((REPOSITORY / "tools/assets/generate/animations" / group).glob("*.json")):
                self.assertValid(
                    json.loads(path.read_text(encoding="utf-8")),
                    "animation.schema.json",
                    path.relative_to(REPOSITORY).as_posix(),
                )
        for path in sorted((REPOSITORY / "tools/assets/generate/tutorial").glob("*.json")):
            self.assertValid(
                json.loads(path.read_text(encoding="utf-8")),
                "tutorial.schema.json",
                path.relative_to(REPOSITORY).as_posix(),
            )

    def test_generated_assets_validate_when_present(self):
        assets = REPOSITORY / "assets/v1"
        if not assets.is_dir():
            self.skipTest("assets/v1 not generated")

        index = assets / "packages/index.json"
        if index.is_file():
            self.assertValid(json.loads(index.read_text("utf-8")), "packages-index.schema.json", "packages/index.json")

        theme = assets / "themes/default/theme.json"
        if theme.is_file():
            self.assertValid(json.loads(theme.read_text("utf-8")), "theme.schema.json", "themes/default/theme.json")

        animations = assets / "themes/default/animations"
        if animations.is_dir():
            for path in sorted(animations.rglob("*.json")):
                rel = path.relative_to(REPOSITORY).as_posix()
                raw = json.loads(path.read_text("utf-8"))
                self.assertValid(raw, "animation.schema.json", rel)
                if "_base" in raw:
                    merged = resolve_animation_json(path)
                    self.assertValid(merged, "animation.schema.json", f"{rel} (merged)")

        tutorial_dir = assets / "tutorial"
        if tutorial_dir.is_dir():
            for path in sorted(tutorial_dir.glob("*.json")):
                self.assertValid(
                    json.loads(path.read_text("utf-8")),
                    "tutorial.schema.json",
                    path.relative_to(REPOSITORY).as_posix(),
                )

    def test_packages_index_constraints(self):
        self.assertValid(
            {"$schema": "../../schemas/v1/packages-index.schema.json", "formatVersion": 1,
             "packages": ["res://packages/demo/package.json"]},
            "packages-index.schema.json",
        )
        self.assertInvalid({"formatVersion": 3, "packages": []}, "packages-index.schema.json")
        self.assertInvalid({"formatVersion": 1, "packages": ["packages/demo/package.json"]}, "packages-index.schema.json")
        self.assertInvalid({"formatVersion": 1, "packages": [], "extra": True}, "packages-index.schema.json")

    def test_package_and_song_constraints(self):
        pkg = {
            "formatVersion": 1, "id": "demo.pack", "name": "Demo", "author": "Author", "version": 1,
            "songs": ["song_a"], "ranks": ["rank_a"], "decorations": {"titles": ["title-1"]},
        }
        self.assertValid(pkg, "package.schema.json")
        self.assertInvalid({k: v for k, v in pkg.items() if k != "formatVersion"}, "package.schema.json")
        self.assertInvalid({**pkg, "formatVersion": 2}, "package.schema.json")
        self.assertInvalid({**pkg, "version": "1.0.0"}, "package.schema.json")
        self.assertInvalid({**pkg, "version": 0}, "package.schema.json")
        self.assertInvalid({**pkg, "id": "../bad"}, "package.schema.json")
        self.assertInvalid({**pkg, "author": ""}, "package.schema.json")
        self.assertInvalid({**pkg, "unknownField": 1}, "package.schema.json")

        song = {
            "formatVersion": 1, "id": "demo_song", "name": "Demo Song", "author": "Artist",
            "version": 1, "genre": "Electronic",
            "cover": "cover.png", "audio": ["a.ogg", "b.ogg"], "preview": "preview.ogg",
            "bpm": 150, "duration": [120.5, 125.0],
            "bga": [None, {"file": "package:bga/demo.mp4", "loop": {"start": 0, "end": 10.5}}],
            "charts": [
                {"id": "c1", "file": "maps/normal.json", "difficulty": "NORMAL", "level": 5},
                {"id": "c2", "file": "maps/hard.json", "difficulty": "HARD", "level": 9},
            ],
        }
        self.assertValid(song, "song.schema.json")
        self.assertInvalid({k: v for k, v in song.items() if k != "version"}, "song.schema.json")
        self.assertInvalid({**song, "version": "1.0.0"}, "song.schema.json")
        self.assertInvalid({**song, "version": 0}, "song.schema.json")
        self.assertInvalid({k: v for k, v in song.items() if k != "formatVersion"}, "song.schema.json")
        self.assertInvalid({**song, "charts": []}, "song.schema.json")
        self.assertInvalid({**song, "bga": {"file": "../escape.mp4"}}, "song.schema.json")
        self.assertInvalid({**song, "extra": 1}, "song.schema.json")

    def test_rank_and_decoration_constraints(self):
        rank = {
            "formatVersion": 1, "id": "course_1", "name": "Course 1",
            "cover": "cover.png", "preview": "package:preview/shared.ogg",
            "stages": [{"packageId": "demo", "songId": "song_a", "chartId": "c1"}],
            "rewards": [
                {"grade": None, "decorations": {"titles": ["title_1"]}},
                {"grade": "S", "decorations": {"titles": ["title_2"]}},
            ],
        }
        self.assertValid(rank, "rank.schema.json")
        self.assertInvalid({**rank, "formatVersion": 2}, "rank.schema.json")
        self.assertInvalid({**rank, "rewards": [{"grade": "Z", "decorations": {}}]}, "rank.schema.json")
        self.assertInvalid({**rank, "level": -1}, "rank.schema.json")
        self.assertInvalid({**rank, "extra": 1}, "rank.schema.json")

        dec = {
            "id": "char_1", "name": "Char 1", "preview": "thumb.png",
            "health": {"max": 25, "perfect": 10, "good": -50, "miss": -10},
            "start": "idle",
            "clips": {
                "loop": {"frames": ["idle_0.png", "idle_1.png"], "fps": 4, "loop": True}
            },
            "actions": {
                "idle": {
                    "frames": ["idle_0.png", "idle_1.png"],
                    "duration": 0.5,
                    "loop": True,
                    "frame": {"ease": "step", "keys": [[0, 0], [0.25, 1]]},
                    "opacity": {"from": 0.5, "to": 1, "ease": "smooth"},
                    "edge": {"to": "idle", "at": 1, "when": [["Collision", True]], "blend": [0.2, "cycles"]},
                    "after": {"to": "idle", "cycles": [1, 2], "trigger": "done"},
                }
            },
        }
        self.assertValid(dec, "decoration.schema.json")
        self.assertInvalid({**dec, "id": "BadUpper"}, "decoration.schema.json")
        self.assertInvalid({**dec, "health": {"max": -100}}, "decoration.schema.json")
        self.assertInvalid({**dec, "images": []}, "decoration.schema.json")
        self.assertInvalid({**dec, "extra": 1}, "decoration.schema.json")

    def test_chart_tutorial_and_resource_index_constraints(self):
        chart = {
            "song": "Demo", "songId": "s1", "mapId": "m1", "difficulty": "HARD", "level": 8,
            "barPerMin": 37.5, "timeOffset": 0.0, "leftRegion": 1, "rightRegion": 2,
            "notes": [{"m_id": 0, "m_type": 0, "m_time": 1.0, "m_position": 2.5, "m_width": 1.0, "m_subId": -1}],
            "notesLeft": [], "notesRight": [],
        }
        self.assertValid(chart, "chart.schema.json")
        self.assertValid({**chart, "leftRegion": 3, "rightRegion": 3}, "chart.schema.json")
        self.assertValid(
            {k: v for k, v in chart.items() if k not in ("leftRegion", "rightRegion")},
            "chart.schema.json",
        )
        self.assertInvalid({**chart, "leftRegion": 4}, "chart.schema.json")
        self.assertInvalid({**chart, "songId": "bad/id"}, "chart.schema.json")
        self.assertInvalid({**chart, "notes": [{**chart["notes"][0], "m_type": 9}]}, "chart.schema.json")
        self.assertInvalid({**chart, "extra": 1}, "chart.schema.json")

        tutorial = {
            **chart,
            "song": {"en": "Tutorial", "zh-Hans": "教程", "zh-Hant": "教學", "ja": "チュートリアル"},
            "audio": "tutorial.ogg",
            "hints": [{"bar": 0, "text": {"en": "Tap", "zh-Hans": "点击", "zh-Hant": "點擊", "ja": "タップ"}}],
        }
        self.assertValid(tutorial, "tutorial.schema.json")
        self.assertInvalid({**tutorial, "hints": []}, "tutorial.schema.json")
        self.assertInvalid({**tutorial, "appendedVia": "should-fail"}, "tutorial.schema.json")

    def test_theme_and_animation_constraints(self):
        theme = {
            "formatVersion": 1, "id": "example.theme", "name": "Example", "author": "Author", "version": 1,
            "notes": {"hold": {"tailPivot": 0.3, "patternLength": 180, "patternOpacity": 0.5, "chordLength": 180}},
            "hud": {"colors": {"score": "#FFFFFFFF", "apGlow": "#50E5F4FF"}},
            "startup": {"logo": "startup/logo.png", "background": "#0A121CFF"},
            "animations": {"startup": "animations/startup/scene.json"},
        }
        self.assertValid(theme, "theme.schema.json")
        self.assertInvalid({**theme, "version": "1.0.0"}, "theme.schema.json")
        self.assertInvalid({**theme, "version": 0}, "theme.schema.json")
        self.assertValid({**theme, "animations": {"startup": None}}, "theme.schema.json")
        self.assertValid({**theme, "audio": {"effects": {"hit": "a.ogg", "chain": {"perfect": "b.ogg"}}}}, "theme.schema.json")
        self.assertValid({**theme, "audio": {"effects": {"hit": {"good": "a.ogg"}, "chain": {"perfect": "b.ogg", "good": "c.ogg"}}}}, "theme.schema.json")
        self.assertInvalid({**theme, "audio": {"effects": {"hit": {}}}}, "theme.schema.json")
        self.assertInvalid({**theme, "audio": {"effects": {"chain": {"miss": "a.ogg"}}}}, "theme.schema.json")
        self.assertInvalid({**theme, "startup": {"background": "#FFF"}}, "theme.schema.json")
        self.assertValid(
            {"duration": 8, "loop": True, "bpm": 120, "textures": {"solid": "textures/solid.png"},
             "layers": {"bg": {"type": "sprite", "texture": "solid", "size": [1920, 1080],
                               "pos": [960, 540],
                               "opacity": {"wave": "sine", "period": "4b", "amp": 0.2, "base": 0.8}}}},
            "animation.schema.json",
        )
        self.assertInvalid({**theme, "formatVersion": 2}, "theme.schema.json")
        self.assertInvalid({**theme, "hud": {"colors": {"score": "#FFF"}}}, "theme.schema.json")
        self.assertInvalid({**theme, "notes": {"hold": {"tailPivot": 1.5}}}, "theme.schema.json")
        self.assertInvalid({**theme, "extra": 1}, "theme.schema.json")

        patch = {"_base": "_common.json", "textures": {"badge": "textures/A.png", "old": None},
                 "layers": {"halo": {"size": {"range": [48, 64]}}}}
        self.assertValid(patch, "animation.schema.json")
        self.assertInvalid({"_base": "../escape.json"}, "animation.schema.json")
        self.assertInvalid(
            {"duration": 0.4, "layers": {"beam": {"type": "sprite", "texture": "mixer", "size": [0, 10]}}},
            "animation.schema.json",
        )
        self.assertInvalid(
            {"duration": 0.4, "layers": {"beam": {"type": "sprite", "texture": "mixer"}}, "extra": 1},
            "animation.schema.json",
        )
        self.assertInvalid(
            {"duration": 2, "vertices": "v.bin", "textures": {"t": "a.png"},
             "meshes": {"m": {"uv": [[0, 0]], "indices": [0, 0, 0], "offset": 4, "frames": 1}},
             "layers": {"l": {"type": "mesh", "texture": "t", "mesh": "m", "frame": 0}}},
            "animation.schema.json",
        )


if __name__ == "__main__":
    unittest.main()

"""Import AQUARIA content from Data/*.json into the project. Safe to run repeatedly.

- Data/species.json       -> /Game/Aquaria/Data/Species/<asset_name>  (UAquariaSpeciesDefinition), and
  /Game/Aquaria/Data/Species/<catalog_asset_name> (UAquariaSpeciesCatalog) listing every species in file order;
  a species' visual "mesh" names its art, /Game/Aquaria/Art/Fish/<name> (M39; null: the placeholder),
  which Scripts/Editor/ImportArt.py imports: run it first
- Data/filter_media.json  -> /Game/Aquaria/Data/Media/<asset_name>    (UAquariaFilterMediaDefinition), and
  /Game/Aquaria/Data/Media/<catalog_asset_name> (UAquariaFilterMediaCatalog) listing every medium in file order
- Data/filter_models.json -> /Game/Aquaria/Data/Filters/<asset_name>  (UAquariaFilterModelDefinition), each
  media slot a copy of the filter_media.json medium it names
- Data/scape_items.json   -> /Game/Aquaria/Data/Scape/<asset_name>    (UAquariaScapeItemDefinition), and
  /Game/Aquaria/Data/Scape/<catalog_asset_name> (UAquariaScapeCatalog) listing every item in file order;
  an item's "meshes" name its art, /Game/Aquaria/Art/Scape/<name> (M37), which
  Scripts/Editor/ImportArt.py imports: run it first
- Data/equipment.json     -> /Game/Aquaria/Data/Equipment/<asset_name> (UAquariaHeaterDefinition for kind
  "heater", UAquariaLightDefinition for "light", UAquariaAirPumpDefinition for "air_pump",
  UAquariaFeederDefinition for "feeder"), and
  /Game/Aquaria/Data/Equipment/<catalog_asset_name> (UAquariaEquipmentCatalog) listing every entry
  in file order, and every filter model of filter_models.json (its Filters, in that file's order)
- Data/objectives.json    -> /Game/Aquaria/Data/Objectives/<asset_name> (UAquariaObjectiveDefinition), and
  /Game/Aquaria/Data/Objectives/<catalog_asset_name> (UAquariaObjectiveCatalog) listing every objective
  in file order
- Data/tank_formats.json  -> /Game/Aquaria/Data/Tanks/<asset_name>    (UAquariaTankFormatDefinition), and
  /Game/Aquaria/Data/Tanks/<catalog_asset_name> (UAquariaTankFormatCatalog) listing every format in
  file order (M23): the formats the room sells
- Data/tank_setup.json    -> the single AAquariaTankActor in the startup map (created if missing),
  including its TankId (tank_id), so the startup tank's identity is reproducible, its format (and
  the format's geometry) and the format catalog, its aquascape catalog and starting aquascape, its
  filter media catalog, its room, its heater, light, air pump and feeder, its equipment catalog,
  the objective catalog and the species catalog.

Every species, filter, medium, aquascape item, equipment entry and tank format has an "unlock" (M20): the
reputation the player must have reached (min_reputation, 0..100) and the objectives they must have
completed (objectives, ids from objectives.json) before it is offered; 0 and [] offer it from the
start.

The import runs in stages and writes nothing unless every stage succeeds:
1. Check all eight data files: known and required fields, value types, ids, references.
   Every problem is listed at once.
2. Load the map and find (or spawn) the tank.
3. Apply species, media, filter, aquascape item, equipment, objective and tank format values to their
   assets, and each kind to its catalog, in memory.
4. Apply tank_setup.json to the tank, in memory.
5. Validate every asset and the tank with the editor's data validation (the same checks the
   game runs; placeholder data is a warning, not an error).
6. Save the assets and the map that changed. A second run changes no files.

Run headless from the repo root:
    powershell -ExecutionPolicy Bypass -File Scripts/RunEditorScript.ps1 -Script Scripts/Editor/ImportContent.py
The log ends with "[AQUARIA] ImportContent OK" or "[AQUARIA] ImportContent FAILED"; the runner
exits 1 unless the OK line is there and no Python error was logged.
"""

import json
import math
import os
import re

import unreal

SPECIES_PATH = "/Game/Aquaria/Data/Species"
FILTER_PATH = "/Game/Aquaria/Data/Filters"
MEDIA_PATH = "/Game/Aquaria/Data/Media"
SCAPE_PATH = "/Game/Aquaria/Data/Scape"
SCAPE_ART_PATH = "/Game/Aquaria/Art/Scape"
FISH_ART_PATH = "/Game/Aquaria/Art/Fish"
EQUIPMENT_PATH = "/Game/Aquaria/Data/Equipment"
OBJECTIVES_PATH = "/Game/Aquaria/Data/Objectives"
TANKS_PATH = "/Game/Aquaria/Data/Tanks"
SUPPORTED_SCHEMA = 1
# tank_setup.json names its format (schema 2, M23); schema 1 gave its geometry.
TANK_SETUP_SCHEMA = 2

ID_PATTERN = re.compile(r"^[a-z0-9_]+(\.[a-z0-9_]+)+$")
ASSET_NAME_PATTERN = re.compile(r"^[A-Za-z][A-Za-z0-9_]*$")
TANK_ID_PATTERN = re.compile(r"^[0-9A-Fa-f]{32}$")


class ImportError_(RuntimeError):
    pass


# ----------------------------------------------------------------------------- stage 1: check the data files

def project_file(*parts):
    root = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    return os.path.join(root, *parts)


def read_json(name):
    path = project_file("Data", name)
    try:
        with open(path, "r", encoding="utf-8") as handle:
            return json.load(handle)
    except (OSError, ValueError) as error:
        raise ImportError_(f"{name}: cannot be read as JSON ({error}).") from error


def kind(value):
    if value is None:
        return "null"
    if isinstance(value, bool):
        return "a boolean"
    if isinstance(value, int):
        return "an integer"
    if isinstance(value, float):
        return "a number" if math.isfinite(value) else "a non-finite number"
    if isinstance(value, str):
        return "a string"
    if isinstance(value, list):
        return "a list"
    if isinstance(value, dict):
        return "an object"
    return type(value).__name__


def is_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def is_text(value):
    return isinstance(value, str) and value.strip() != ""


def enum_name(text):
    return str(text).strip().upper()


class Checker:
    """Collects every problem in one data file as "<file> <where>: <field> <problem>"."""

    def __init__(self, file_name, problems):
        self.file_name = file_name
        self.problems = problems

    def report(self, where, field, message):
        location = f"{self.file_name} {where}" if where else self.file_name
        self.problems.append(f"{location}: {field} {message}" if field else f"{location}: {message}")

    def fields(self, value, where, field, required):
        """value must be an object with exactly the required keys. Returns it, or None."""
        if not isinstance(value, dict):
            self.report(where, field or ("the entry" if where else "the file"), f"must be a JSON object (is {kind(value)})")
            return None
        prefix = f"{field}." if field else ""
        for key in required:
            if key not in value:
                self.report(where, prefix + key, "is missing")
        for key in value:
            if key not in required:
                self.report(where, prefix + key, "is not a known field")
        return value

    def _typed(self, container, key, where, prefix, accept, expected):
        if container is None or key not in container:
            return None  # A missing key was reported by fields().
        value = container[key]
        if not accept(value):
            self.report(where, prefix + key, f"must be {expected} (is {kind(value)}: {value!r})")
            return None
        return value

    def number(self, container, key, where, prefix=""):
        return self._typed(container, key, where, prefix, is_number, "a finite number")

    def integer(self, container, key, where, prefix=""):
        return self._typed(container, key, where, prefix, is_int, "a whole number")

    def boolean(self, container, key, where, prefix=""):
        return self._typed(container, key, where, prefix, lambda v: isinstance(v, bool), "true or false")

    def text(self, container, key, where, prefix=""):
        return self._typed(container, key, where, prefix, is_text, "a non-empty string")

    def identifier(self, container, key, where, prefix=""):
        return self._typed(container, key, where, prefix, lambda v: isinstance(v, str) and ID_PATTERN.match(v) is not None,
                           "a lower-case dotted id such as 'species.neon_tetra'")

    def asset_name(self, container, key, where, prefix=""):
        return self._typed(container, key, where, prefix, lambda v: isinstance(v, str) and ASSET_NAME_PATTERN.match(v) is not None,
                           "an asset name (a letter, then letters, digits or _)")

    def enum(self, container, key, where, enum_type, prefix=""):
        value = self.text(container, key, where, prefix)
        if value is not None and not hasattr(enum_type, enum_name(value)):
            self.report(where, prefix + key, f"'{value}' is not a {enum_type.__name__} value")
            return None
        return value

    def numbers(self, container, key, where, counts, prefix=""):
        expected = " or ".join(str(count) for count in counts)
        return self._typed(container, key, where, prefix,
                           lambda v: isinstance(v, list) and len(v) in counts and all(is_number(n) for n in v),
                           f"a list of {expected} finite numbers")

    def items(self, container, key, where, prefix=""):
        value = self._typed(container, key, where, prefix, lambda v: isinstance(v, list), "a list")
        return value if value is not None else []

    def tolerance(self, container, key, where):
        if container is None or key not in container:
            return
        value = self.fields(container[key], where, key, ("min", "max", "preferred"))
        for part in ("min", "max", "preferred"):
            self.number(value, part, where, f"{key}.")

    def header(self, data, list_key, extra=()):
        """Checks the file's top level (with the extra keys) and returns its list of entries."""
        top = self.fields(data, "", "", ("schema_version", "notes", list_key) + tuple(extra))
        if top is None:
            return []
        version = top.get("schema_version")
        if "schema_version" in top and not (is_int(version) and version == SUPPORTED_SCHEMA):
            self.report("", "schema_version", f"must be {SUPPORTED_SCHEMA} (is {version!r})")
        self.text(top, "notes", "")
        return self.items(top, list_key, "")


# The most a price may be, whole coins (AquariaEconomy::MaxPriceCoins), and feeder food a gram
# (UAquariaEquipmentCatalog::MaxFoodCoinsPerGram).
MAX_PRICE_COINS = 1000000
MAX_FOOD_COINS_PER_G = 1000.0


def check_price(checker, container, key, where, prefix=""):
    """A price (M18): whole coins within 0..MAX_PRICE_COINS."""
    value = checker.integer(container, key, where, prefix)
    if value is not None and not 0 <= value <= MAX_PRICE_COINS:
        checker.report(where, prefix + key, f"must be within 0..{MAX_PRICE_COINS} coins (is {value!r})")


# An entry's unlock (M20): the reputation reached and the objectives completed it needs.
UNLOCK_FIELDS = ("min_reputation", "objectives")
MAX_REPUTATION = 100.0
# AquariaUnlocks::MaxRequiredObjectives
MAX_UNLOCK_OBJECTIVES = 8


def check_unlock(checker, entry, where, objective_ids):
    """An entry's "unlock": min_reputation within 0..MAX_REPUTATION and objectives that objectives.json has, none twice."""
    if entry is None or "unlock" not in entry:
        return  # A missing key was reported by fields().
    unlock = checker.fields(entry["unlock"], where, "unlock", UNLOCK_FIELDS)
    reputation = checker.number(unlock, "min_reputation", where, "unlock.")
    if reputation is not None and not 0.0 <= reputation <= MAX_REPUTATION:
        checker.report(where, "unlock.min_reputation", f"must be within 0..{MAX_REPUTATION:g} (is {reputation!r})")
    objectives = checker.items(unlock, "objectives", where, "unlock.")
    if len(objectives) > MAX_UNLOCK_OBJECTIVES:
        checker.report(where, "unlock.objectives", f"may list at most {MAX_UNLOCK_OBJECTIVES} objectives (has {len(objectives)})")
    seen = set()
    for index, objective in enumerate(objectives):
        field = f"unlock.objectives[{index}]"
        if not isinstance(objective, str) or ID_PATTERN.match(objective) is None:
            checker.report(where, field, f"must be an objective id (is {kind(objective)}: {objective!r})")
        elif objective not in objective_ids:
            checker.report(where, field, f"'{objective}' is not an objective in objectives.json")
        elif objective in seen:
            checker.report(where, field, f"'{objective}' is listed twice")
        seen.add(objective)


def entry_where(index, entry):
    if isinstance(entry, dict) and is_text(entry.get("id")):
        return f"entry '{entry['id']}'"
    return f"entry {index}"


def check_unique(checker, entries, key, what):
    seen = {}
    for index, entry in enumerate(entries):
        value = entry.get(key) if isinstance(entry, dict) else None
        if not isinstance(value, str):
            continue
        if value in seen:
            checker.report(entry_where(index, entry), key, f"'{value}' repeats the {what} of {seen[value]}")
        else:
            seen[value] = entry_where(index, entry)


SPECIES_FIELDS = ("id", "asset_name", "common_name", "scientific_name", "data_status", "source_notes", "water_type",
                  "adult_length_cm", "adult_body_mass_g", "temperature_c", "ph", "diet", "temperament",
                  "social_group_minimum", "care_difficulty", "habitat", "care_notes", "unlock", "price_coins", "movement", "animation", "visual")
MOVEMENT_NUMBERS = ("cruise_speed_cm_per_s", "max_speed_cm_per_s", "turn_rate_deg_per_s", "schooling_weight",
                    "swim_height_min_fraction", "swim_height_max_fraction", "wander_radius_cm", "hover_tendency")
ANIMATION_NUMBERS = ("tail_beat_hz", "tail_swing_deg")
FILTER_FIELDS = ("id", "asset_name", "display_name", "data_status", "source_notes", "type", "nominal_flow_lph", "power_w",
                 "rated_tank_volume_l", "media_resistance_factor", "surface_agitation", "air_lift_water_per_air", "pump_life_hours", "media_slots",
                 "footprint_cm", "intake_pipe_radius_cm", "outlet_pipe_radius_cm", "body_color", "maintenance_notes", "price_coins",
                 "service_coins", "unlock")
MEDIA_FIELDS = ("id", "asset_name", "display_name", "data_status", "description", "care_notes", "process",
                "capture_efficiency", "debris_capacity_mg", "bio_capacity_mg_n_per_day", "chemical_target",
                "chemical_capacity_mg", "chemical_efficiency", "price_coins", "unlock")
MEDIA_NUMBERS = ("capture_efficiency", "debris_capacity_mg", "bio_capacity_mg_n_per_day", "chemical_capacity_mg",
                 "chemical_efficiency")
GEOMETRY_FIELDS = ("interior_width_cm", "interior_depth_cm", "interior_height_cm", "water_level_cm", "substrate_depth_cm",
                   "glass_thickness_cm", "stand_height_cm")
SCAPE_FIELDS = ("id", "asset_name", "display_name", "data_status", "description", "category", "plant_zone", "shape",
                "base_size_cm", "min_scale", "max_scale", "sink_fraction", "tannin_mg", "tannin_release_per_day", "color", "meshes",
                "unlock")
# Plants (category "plant") also have "plant", with these fields; other items have none.
PLANT_FIELDS = ("full_dry_mass_mg", "max_growth_per_day", "light_half_saturation", "nitrogen_fraction", "temperature_c")
EQUIPMENT_FIELDS = ("id", "asset_name", "kind", "display_name", "data_status", "description", "care_notes",
                    "min_tank_volume_l", "max_tank_volume_l", "price_coins", "service_coins", "body_color", "unlock")
# equipment.json's supplies (M18): what feeder food and a dose of buffer cost.
SUPPLIES_FIELDS = ("food_coins_per_g", "buffer_dose_coins")
# Each kind of equipment adds one object, named after the kind, with these number fields (and the
# colour and enum fields below). Its ids start with "<kind>.".
EQUIPMENT_KINDS = {
    "heater": ("power_w", "min_setpoint_c", "max_setpoint_c", "thermostat_band_c", "default_setpoint_c", "length_cm",
               "diameter_cm", "life_hours"),
    "light": ("power_w", "intensity", "default_on_hour", "default_off_hour", "length_cm"),
    "air_pump": ("power_w", "airflow_lph", "stone_length_cm", "life_hours"),
    "feeder": ("hopper_capacity_mg", "min_portion_mg", "max_portion_mg", "default_portion_mg", "drum_diameter_cm", "drum_length_cm"),
}
# Whole-number fields and lists of numbers (of any length) of a kind's object.
EQUIPMENT_KIND_INTEGERS = {"feeder": ("max_feedings_per_day", "life_feedings")}
EQUIPMENT_KIND_NUMBER_LISTS = {"feeder": ("default_feeding_hours",)}
EQUIPMENT_KIND_COLORS = {"light": ("light_color",)}
EQUIPMENT_KIND_ENUMS = {"air_pump": {"default_mode": "AquariaAirPumpMode"}}
OBJECTIVE_FIELDS = ("id", "asset_name", "display_name", "data_status", "description", "hint", "kind", "requires", "condition", "reward")
# Each kind of objective (M19) reads these values from its "condition" object, and no others
# (AquariaObjectiveKind; the C++ validation checks their ranges).
OBJECTIVE_KIND_FIELDS = {
    "steady_water": ("hold_hours",),
    "nitrogen_cycle": ("min_bio_maturity", "hold_hours"),
    "school_kept": ("min_health", "hold_hours"),
    "planted_community": ("min_plants", "min_plant_fullness", "min_species", "hold_hours"),
    "clear_water": ("min_bio_maturity", "hold_hours"),
    "cleared_clog": ("clog_load_fraction", "clean_load_fraction", "min_bio_maturity"),
    "care_days": ("days", "min_care"),
    "reputation": ("min_reputation",),
}
OBJECTIVE_INTEGER_FIELDS = ("min_plants", "min_species", "days")
REWARD_FIELDS = ("coins", "reputation", "label")
ROOM_FIELDS = ("mean_temperature_c", "daily_swing_c", "warmest_hour")
TANK_FORMAT_FIELDS = ("id", "asset_name", "display_name", "data_status", "description", "care_notes", "geometry",
                      "starter_filter", "price_coins", "unlock")
TANK_FIELDS = ("schema_version", "notes", "map", "actor_label", "tank_id", "location_cm", "yaw_deg", "filter_model",
               "format", "water", "room", "heater", "light", "air_pump", "feeder", "filter_start", "initial_hunger", "initial_plant_fullness",
               "initial_tannin_fraction", "stocking", "scape")
PLACEMENT_FIELDS = ("item", "position_cm", "yaw_deg", "scale")


def check_species_file(data, problems, objective_ids):
    checker = Checker("species.json", problems)
    entries = checker.header(data, "species", ("catalog_asset_name",))
    if isinstance(data, dict):
        checker.asset_name(data, "catalog_asset_name", "")
    for index, entry in enumerate(entries):
        where = entry_where(index, entry)
        entry = checker.fields(entry, where, "", SPECIES_FIELDS)
        if entry is None:
            continue
        check_unlock(checker, entry, where, objective_ids)
        checker.identifier(entry, "id", where)
        checker.asset_name(entry, "asset_name", where)
        for key in ("common_name", "scientific_name", "source_notes", "habitat", "care_notes"):
            checker.text(entry, key, where)
        checker.enum(entry, "data_status", where, unreal.AquariaDataStatus)
        checker.enum(entry, "water_type", where, unreal.AquariaWaterType)
        checker.enum(entry, "diet", where, unreal.AquariaDiet)
        checker.enum(entry, "temperament", where, unreal.AquariaTemperament)
        checker.enum(entry, "care_difficulty", where, unreal.AquariaCareDifficulty)
        checker.number(entry, "adult_length_cm", where)
        checker.number(entry, "adult_body_mass_g", where)
        checker.integer(entry, "social_group_minimum", where)
        check_price(checker, entry, "price_coins", where)
        checker.tolerance(entry, "temperature_c", where)
        checker.tolerance(entry, "ph", where)
        movement = checker.fields(entry["movement"], where, "movement", MOVEMENT_NUMBERS + ("feeds_from_substrate",)) if "movement" in entry else None
        for key in MOVEMENT_NUMBERS:
            checker.number(movement, key, where, "movement.")
        checker.boolean(movement, "feeds_from_substrate", where, "movement.")
        animation = checker.fields(entry["animation"], where, "animation", ANIMATION_NUMBERS) if "animation" in entry else None
        for key in ANIMATION_NUMBERS:
            checker.number(animation, key, where, "animation.")
        visual = checker.fields(entry["visual"], where, "visual", ("body_color", "fin_color", "body_height_ratio", "body_width_ratio", "mesh")) if "visual" in entry else None
        checker.numbers(visual, "body_color", where, (3, 4), "visual.")
        checker.numbers(visual, "fin_color", where, (3, 4), "visual.")
        checker.number(visual, "body_height_ratio", where, "visual.")
        checker.number(visual, "body_width_ratio", where, "visual.")
        check_fish_mesh(checker, visual, where)
    check_unique(checker, entries, "id", "id")
    check_unique(checker, entries, "asset_name", "asset_name")
    if isinstance(data, dict) and any(isinstance(entry, dict) and entry.get("asset_name") == data.get("catalog_asset_name") for entry in entries):
        checker.report("", "catalog_asset_name", "repeats a species' asset_name")
    return {entry["id"] for entry in entries if isinstance(entry, dict) and isinstance(entry.get("id"), str)}


def check_media_file(data, problems, objective_ids):
    checker = Checker("filter_media.json", problems)
    entries = checker.header(data, "media", ("catalog_asset_name",))
    if isinstance(data, dict):
        checker.asset_name(data, "catalog_asset_name", "")
    for index, entry in enumerate(entries):
        where = entry_where(index, entry)
        entry = checker.fields(entry, where, "", MEDIA_FIELDS)
        if entry is None:
            continue
        check_unlock(checker, entry, where, objective_ids)
        checker.identifier(entry, "id", where)
        checker.asset_name(entry, "asset_name", where)
        for key in ("display_name", "description", "care_notes"):
            checker.text(entry, key, where)
        checker.enum(entry, "data_status", where, unreal.AquariaDataStatus)
        checker.enum(entry, "process", where, unreal.AquariaFilterProcess)
        checker.enum(entry, "chemical_target", where, unreal.AquariaChemicalTarget)
        for key in MEDIA_NUMBERS:
            checker.number(entry, key, where)
        check_price(checker, entry, "price_coins", where)
    check_unique(checker, entries, "id", "id")
    check_unique(checker, entries, "asset_name", "asset_name")
    if isinstance(data, dict) and any(isinstance(entry, dict) and entry.get("asset_name") == data.get("catalog_asset_name") for entry in entries):
        checker.report("", "catalog_asset_name", "repeats a medium's asset_name")
    return {entry["id"] for entry in entries if isinstance(entry, dict) and isinstance(entry.get("id"), str)}


def check_equipment_file(data, problems, objective_ids):
    """Returns the ids of each kind of equipment: {"heater": {...}, "light": {...}, "air_pump": {...}, "feeder": {...}}."""
    checker = Checker("equipment.json", problems)
    entries = checker.header(data, "equipment", ("catalog_asset_name", "supplies"))
    if isinstance(data, dict):
        checker.asset_name(data, "catalog_asset_name", "")
        supplies = checker.fields(data["supplies"], "", "supplies", SUPPLIES_FIELDS) if "supplies" in data else None
        food = checker.number(supplies, "food_coins_per_g", "", "supplies.")
        if food is not None and not 0.0 <= food <= MAX_FOOD_COINS_PER_G:
            checker.report("", "supplies.food_coins_per_g", f"must be within 0..{MAX_FOOD_COINS_PER_G:g} (is {food!r})")
        check_price(checker, supplies, "buffer_dose_coins", "", "supplies.")
    ids_by_kind = {equipment_kind: set() for equipment_kind in EQUIPMENT_KINDS}
    for index, entry in enumerate(entries):
        where = entry_where(index, entry)
        equipment_kind = entry.get("kind") if isinstance(entry, dict) else None
        kind_fields = EQUIPMENT_KINDS.get(equipment_kind)
        if isinstance(entry, dict) and kind_fields is None:
            checker.report(where, "kind", f"must be one of {', '.join(sorted(EQUIPMENT_KINDS))} (is {equipment_kind!r})")
        entry = checker.fields(entry, where, "", EQUIPMENT_FIELDS + ((equipment_kind,) if kind_fields else ()))
        if entry is None:
            continue
        check_unlock(checker, entry, where, objective_ids)
        checker.identifier(entry, "id", where)
        checker.asset_name(entry, "asset_name", where)
        for key in ("display_name", "description", "care_notes"):
            checker.text(entry, key, where)
        checker.enum(entry, "data_status", where, unreal.AquariaDataStatus)
        for key in ("min_tank_volume_l", "max_tank_volume_l"):
            checker.number(entry, key, where)
        for key in ("price_coins", "service_coins"):
            check_price(checker, entry, key, where)
        checker.numbers(entry, "body_color", where, (3, 4))
        if kind_fields is None:
            continue
        identifier = entry.get("id")
        if isinstance(identifier, str) and not identifier.startswith(equipment_kind + "."):
            checker.report(where, "id", f"must start with '{equipment_kind}.' for kind '{equipment_kind}'")
        colors = EQUIPMENT_KIND_COLORS.get(equipment_kind, ())
        enums = EQUIPMENT_KIND_ENUMS.get(equipment_kind, {})
        integers = EQUIPMENT_KIND_INTEGERS.get(equipment_kind, ())
        number_lists = EQUIPMENT_KIND_NUMBER_LISTS.get(equipment_kind, ())
        all_fields = kind_fields + colors + tuple(enums) + integers + number_lists
        values = checker.fields(entry[equipment_kind], where, equipment_kind, all_fields) if equipment_kind in entry else None
        for key in kind_fields:
            checker.number(values, key, where, f"{equipment_kind}.")
        for key in integers:
            checker.integer(values, key, where, f"{equipment_kind}.")
        for key in number_lists:
            checker._typed(values, key, where, f"{equipment_kind}.", lambda v: isinstance(v, list) and all(is_number(n) for n in v), "a list of finite numbers")
        for key in colors:
            checker.numbers(values, key, where, (3, 4), f"{equipment_kind}.")
        for key, enum_type in enums.items():
            checker.enum(values, key, where, getattr(unreal, enum_type), f"{equipment_kind}.")
        if isinstance(identifier, str):
            ids_by_kind[equipment_kind].add(identifier)
    check_unique(checker, entries, "id", "id")
    check_unique(checker, entries, "asset_name", "asset_name")
    if isinstance(data, dict) and any(isinstance(entry, dict) and entry.get("asset_name") == data.get("catalog_asset_name") for entry in entries):
        checker.report("", "catalog_asset_name", "repeats an entry's asset_name")
    return ids_by_kind


def check_filter_file(data, problems, media_ids, objective_ids):
    checker = Checker("filter_models.json", problems)
    entries = checker.header(data, "filters")
    for index, entry in enumerate(entries):
        where = entry_where(index, entry)
        entry = checker.fields(entry, where, "", FILTER_FIELDS)
        if entry is None:
            continue
        check_unlock(checker, entry, where, objective_ids)
        checker.identifier(entry, "id", where)
        checker.asset_name(entry, "asset_name", where)
        for key in ("display_name", "source_notes", "maintenance_notes"):
            checker.text(entry, key, where)
        checker.enum(entry, "data_status", where, unreal.AquariaDataStatus)
        checker.enum(entry, "type", where, unreal.AquariaFilterType)
        for key in ("nominal_flow_lph", "power_w", "rated_tank_volume_l", "media_resistance_factor", "surface_agitation",
                    "air_lift_water_per_air", "pump_life_hours", "intake_pipe_radius_cm", "outlet_pipe_radius_cm"):
            checker.number(entry, key, where)
        for key in ("price_coins", "service_coins"):
            check_price(checker, entry, key, where)
        checker.numbers(entry, "body_color", where, (3, 4))
        footprint = checker.fields(entry["footprint_cm"], where, "footprint_cm", ("depth", "width", "height")) if "footprint_cm" in entry else None
        for key in ("depth", "width", "height"):
            checker.number(footprint, key, where, "footprint_cm.")
        slots = checker.items(entry, "media_slots", where)
        for slot_index, media_id in enumerate(slots):
            field = f"media_slots[{slot_index}]"
            if not (isinstance(media_id, str) and ID_PATTERN.match(media_id) is not None):
                checker.report(where, field, f"must be a medium id such as 'media.coarse_sponge' (is {kind(media_id)}: {media_id!r})")
            elif media_id not in media_ids:
                checker.report(where, field, f"'{media_id}' is not in filter_media.json")
            elif media_id in slots[:slot_index]:
                checker.report(where, field, f"'{media_id}' is already in another slot")
    check_unique(checker, entries, "id", "id")
    check_unique(checker, entries, "asset_name", "asset_name")
    return {entry["id"] for entry in entries if isinstance(entry, dict) and isinstance(entry.get("id"), str)}


def check_scape_file(data, problems, objective_ids):
    checker = Checker("scape_items.json", problems)
    entries = checker.header(data, "items", ("catalog_asset_name",))
    if isinstance(data, dict):
        checker.asset_name(data, "catalog_asset_name", "")
    for index, entry in enumerate(entries):
        where = entry_where(index, entry)
        is_plant = isinstance(entry, dict) and entry.get("category") == "plant"
        entry = checker.fields(entry, where, "", SCAPE_FIELDS + (("plant",) if is_plant else ()))
        check_unlock(checker, entry, where, objective_ids)
        if entry is None:
            continue
        plant = checker.fields(entry["plant"], where, "plant", PLANT_FIELDS) if is_plant and "plant" in entry else None
        for key in PLANT_FIELDS[:-1]:
            checker.number(plant, key, where, "plant.")
        temperature = checker.fields(plant["temperature_c"], where, "plant.temperature_c", ("min", "max")) if plant is not None and "temperature_c" in plant else None
        for key in ("min", "max"):
            checker.number(temperature, key, where, "plant.temperature_c.")
        checker.identifier(entry, "id", where)
        checker.asset_name(entry, "asset_name", where)
        for key in ("display_name", "description"):
            checker.text(entry, key, where)
        checker.enum(entry, "data_status", where, unreal.AquariaDataStatus)
        checker.enum(entry, "category", where, unreal.AquariaScapeCategory)
        checker.enum(entry, "plant_zone", where, unreal.AquariaPlantZone)
        checker.enum(entry, "shape", where, unreal.AquariaScapeShape)
        size = checker.fields(entry["base_size_cm"], where, "base_size_cm", ("depth", "width", "height")) if "base_size_cm" in entry else None
        for key in ("depth", "width", "height"):
            checker.number(size, key, where, "base_size_cm.")
        for key in ("min_scale", "max_scale", "sink_fraction", "tannin_mg", "tannin_release_per_day"):
            checker.number(entry, key, where)
        checker.numbers(entry, "color", where, (3, 4))
        check_scape_meshes(checker, entry, where)
    check_unique(checker, entries, "id", "id")
    check_unique(checker, entries, "asset_name", "asset_name")
    if isinstance(data, dict) and any(isinstance(entry, dict) and entry.get("asset_name") == data.get("catalog_asset_name") for entry in entries):
        checker.report("", "catalog_asset_name", "repeats an item's asset_name")
    return {entry["id"] for entry in entries if isinstance(entry, dict) and isinstance(entry.get("id"), str)}


def scape_mesh_path(name):
    return f"{SCAPE_ART_PATH}/{name}.{name}"


def check_scape_meshes(checker, entry, where):
    """meshes: art mesh names, each an imported static mesh (ImportArt.py), none twice; [] for none."""
    meshes = checker.items(entry, "meshes", where)
    seen = set()
    for index, name in enumerate(meshes):
        field = f"meshes[{index}]"
        if not isinstance(name, str) or ASSET_NAME_PATTERN.match(name) is None:
            checker.report(where, field, f"must be an asset name (is {kind(name)}: {name!r})")
            continue
        if name in seen:
            checker.report(where, field, f"names {name} twice")
        seen.add(name)
        path = scape_mesh_path(name)
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            checker.report(where, field, f"{path} does not exist: run Scripts/Editor/ImportArt.py first")
        elif not isinstance(unreal.EditorAssetLibrary.load_asset(path), unreal.StaticMesh):
            checker.report(where, field, f"{path} is not a static mesh")


def fish_mesh_path(name):
    return f"{FISH_ART_PATH}/{name}.{name}"


def check_fish_mesh(checker, visual, where):
    """visual.mesh: the species' art mesh name, an imported static mesh (ImportArt.py), or null for
    the placeholder."""
    if visual is None or "mesh" not in visual or visual["mesh"] is None:
        return
    name = visual["mesh"]
    if not isinstance(name, str) or ASSET_NAME_PATTERN.match(name) is None:
        checker.report(where, "visual.mesh", f"must be an asset name or null (is {kind(name)}: {name!r})")
        return
    path = fish_mesh_path(name)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        checker.report(where, "visual.mesh", f"{path} does not exist: run Scripts/Editor/ImportArt.py first")
    elif not isinstance(unreal.EditorAssetLibrary.load_asset(path), unreal.StaticMesh):
        checker.report(where, "visual.mesh", f"{path} is not a static mesh")


def check_objectives_file(data, problems):
    checker = Checker("objectives.json", problems)
    entries = checker.header(data, "objectives", ("catalog_asset_name",))
    if isinstance(data, dict):
        checker.asset_name(data, "catalog_asset_name", "")
    ids = {entry["id"] for entry in entries if isinstance(entry, dict) and isinstance(entry.get("id"), str)}
    for index, entry in enumerate(entries):
        where = entry_where(index, entry)
        entry = checker.fields(entry, where, "", OBJECTIVE_FIELDS)
        if entry is None:
            continue
        objective_id = checker.identifier(entry, "id", where)
        if objective_id is not None and not objective_id.startswith("objective."):
            checker.report(where, "id", f"must start with 'objective.' (is {objective_id!r})")
        checker.asset_name(entry, "asset_name", where)
        for key in ("display_name", "description", "hint"):
            checker.text(entry, key, where)
        checker.enum(entry, "data_status", where, unreal.AquariaDataStatus)
        kind_name = checker.enum(entry, "kind", where, unreal.AquariaObjectiveKind)
        for required_index, required in enumerate(checker.items(entry, "requires", where)):
            field = f"requires[{required_index}]"
            if not isinstance(required, str) or ID_PATTERN.match(required) is None:
                checker.report(where, field, f"must be an objective id (is {kind(required)}: {required!r})")
            elif required not in ids:
                checker.report(where, field, f"'{required}' is not an objective in this file")
            elif required == objective_id:
                checker.report(where, field, "names the objective itself")
        wanted = OBJECTIVE_KIND_FIELDS.get(str(kind_name).lower()) if kind_name is not None else None
        if wanted is not None and "condition" in entry:
            condition = checker.fields(entry["condition"], where, "condition", wanted)
            for key in wanted:
                if key in OBJECTIVE_INTEGER_FIELDS:
                    checker.integer(condition, key, where, "condition.")
                else:
                    checker.number(condition, key, where, "condition.")
        if "reward" in entry:
            reward = checker.fields(entry["reward"], where, "reward", REWARD_FIELDS)
            check_price(checker, reward, "coins", where, "reward.")
            checker.number(reward, "reputation", where, "reward.")
            checker.text(reward, "label", where, "reward.")
    check_unique(checker, entries, "id", "id")
    check_unique(checker, entries, "asset_name", "asset_name")
    if isinstance(data, dict) and any(isinstance(entry, dict) and entry.get("asset_name") == data.get("catalog_asset_name") for entry in entries):
        checker.report("", "catalog_asset_name", "repeats an objective's asset_name")
    return ids


def check_tank_formats_file(data, problems, filter_ids, objective_ids):
    checker = Checker("tank_formats.json", problems)
    entries = checker.header(data, "formats", ("catalog_asset_name",))
    if isinstance(data, dict):
        checker.asset_name(data, "catalog_asset_name", "")
    if isinstance(data, dict) and isinstance(data.get("formats"), list) and not entries:
        checker.report("", "formats", "must list at least one format")
    for index, entry in enumerate(entries):
        where = entry_where(index, entry)
        entry = checker.fields(entry, where, "", TANK_FORMAT_FIELDS)
        if entry is None:
            continue
        check_unlock(checker, entry, where, objective_ids)
        format_id = checker.identifier(entry, "id", where)
        if format_id is not None and not format_id.startswith("tank."):
            checker.report(where, "id", f"must start with 'tank.' (is {format_id!r})")
        checker.asset_name(entry, "asset_name", where)
        for key in ("display_name", "description", "care_notes"):
            checker.text(entry, key, where)
        checker.enum(entry, "data_status", where, unreal.AquariaDataStatus)
        geometry = checker.fields(entry["geometry"], where, "geometry", GEOMETRY_FIELDS) if "geometry" in entry else None
        for key in GEOMETRY_FIELDS:
            checker.number(geometry, key, where, "geometry.")
        starter = checker.identifier(entry, "starter_filter", where)
        if starter is not None and starter not in filter_ids:
            checker.report(where, "starter_filter", f"'{starter}' is not in filter_models.json")
        check_price(checker, entry, "price_coins", where)
    check_unique(checker, entries, "id", "id")
    check_unique(checker, entries, "asset_name", "asset_name")
    if isinstance(data, dict) and any(isinstance(entry, dict) and entry.get("asset_name") == data.get("catalog_asset_name") for entry in entries):
        checker.report("", "catalog_asset_name", "repeats a format's asset_name")
    return {entry["id"] for entry in entries if isinstance(entry, dict) and isinstance(entry.get("id"), str)}


def check_tank_file(data, problems, species_ids, filter_ids, scape_ids, equipment_ids, format_ids):
    checker = Checker("tank_setup.json", problems)
    setup = checker.fields(data, "", "", TANK_FIELDS)
    if setup is None:
        return
    version = setup.get("schema_version")
    if "schema_version" in setup and not (is_int(version) and version == TANK_SETUP_SCHEMA):
        hint = " (schema 1 gave a geometry block; name a tank_formats.json format instead)" if version == 1 else ""
        checker.report("", "schema_version", f"must be {TANK_SETUP_SCHEMA} (is {version!r}){hint}")
    checker.text(setup, "notes", "")
    map_path = checker.text(setup, "map", "")
    if map_path is not None and not map_path.startswith("/Game/"):
        checker.report("", "map", f"must be a /Game/ package path (is {map_path!r})")
    checker.text(setup, "actor_label", "")
    tank_id = checker.text(setup, "tank_id", "")
    if tank_id is not None and (TANK_ID_PATTERN.match(tank_id) is None or int(tank_id, 16) == 0):
        checker.report("", "tank_id", f"must be 32 hexadecimal digits and not all zero (is {tank_id!r})")
    checker.numbers(setup, "location_cm", "", (3,))
    checker.number(setup, "yaw_deg", "")
    filter_model = checker.identifier(setup, "filter_model", "")
    if filter_model is not None and filter_model not in filter_ids:
        checker.report("", "filter_model", f"'{filter_model}' is not in filter_models.json")
    tank_format = checker.identifier(setup, "format", "")
    if tank_format is not None and tank_format not in format_ids:
        checker.report("", "format", f"'{tank_format}' is not in tank_formats.json")
    water = checker.fields(setup["water"], "", "water", ("temperature_c", "ph", "kh_dkh")) if "water" in setup else None
    for key in ("temperature_c", "ph", "kh_dkh"):
        checker.number(water, key, "", "water.")
    room = checker.fields(setup["room"], "", "room", ROOM_FIELDS) if "room" in setup else None
    for key in ROOM_FIELDS:
        checker.number(room, key, "", "room.")
    if setup.get("heater") is not None:
        heater = checker.fields(setup["heater"], "", "heater", ("model", "setpoint_c"))
        model = checker.identifier(heater, "model", "", "heater.")
        if model is not None and model not in equipment_ids["heater"]:
            checker.report("", "heater.model", f"'{model}' is not a heater in equipment.json")
        checker.number(heater, "setpoint_c", "", "heater.")
    if setup.get("light") is not None:
        light = checker.fields(setup["light"], "", "light", ("model", "on_hour", "off_hour"))
        model = checker.identifier(light, "model", "", "light.")
        if model is not None and model not in equipment_ids["light"]:
            checker.report("", "light.model", f"'{model}' is not a light in equipment.json")
        for key in ("on_hour", "off_hour"):
            checker.number(light, key, "", "light.")
    if setup.get("air_pump") is not None:
        air_pump = checker.fields(setup["air_pump"], "", "air_pump", ("model", "mode"))
        model = checker.identifier(air_pump, "model", "", "air_pump.")
        if model is not None and model not in equipment_ids["air_pump"]:
            checker.report("", "air_pump.model", f"'{model}' is not an air pump in equipment.json")
        checker.enum(air_pump, "mode", "", unreal.AquariaAirPumpMode, "air_pump.")
    if setup.get("feeder") is not None:
        feeder = checker.fields(setup["feeder"], "", "feeder", ("model", "powered"))
        model = checker.identifier(feeder, "model", "", "feeder.")
        if model is not None and model not in equipment_ids["feeder"]:
            checker.report("", "feeder.model", f"'{model}' is not a feeder in equipment.json")
        checker.boolean(feeder, "powered", "", "feeder.")
    start = checker.fields(setup["filter_start"], "", "filter_start", ("initial_aob_maturity", "initial_nob_maturity")) if "filter_start" in setup else None
    for key in ("initial_aob_maturity", "initial_nob_maturity"):
        checker.number(start, key, "", "filter_start.")
    checker.number(setup, "initial_hunger", "")
    checker.number(setup, "initial_plant_fullness", "")
    checker.number(setup, "initial_tannin_fraction", "")
    for index, entry in enumerate(checker.items(setup, "stocking", "")):
        prefix = f"stocking[{index}]"
        entry = checker.fields(entry, "", prefix, ("species", "count"))
        species = checker.identifier(entry, "species", "", prefix + ".")
        if species is not None and species not in species_ids:
            checker.report("", prefix + ".species", f"'{species}' is not in species.json")
        checker.integer(entry, "count", "", prefix + ".")
    for index, placement in enumerate(checker.items(setup, "scape", "")):
        prefix = f"scape[{index}]"
        placement = checker.fields(placement, "", prefix, PLACEMENT_FIELDS)
        item = checker.identifier(placement, "item", "", prefix + ".")
        if item is not None and item not in scape_ids:
            checker.report("", prefix + ".item", f"'{item}' is not in scape_items.json")
        checker.numbers(placement, "position_cm", "", (2,), prefix + ".")
        checker.number(placement, "yaw_deg", "", prefix + ".")
        checker.number(placement, "scale", "", prefix + ".")


def read_and_check_data():
    """Stage 1: reads all eight files and raises one error listing every problem."""
    species_data = read_json("species.json")
    media_data = read_json("filter_media.json")
    filter_data = read_json("filter_models.json")
    scape_data = read_json("scape_items.json")
    equipment_data = read_json("equipment.json")
    objectives_data = read_json("objectives.json")
    formats_data = read_json("tank_formats.json")
    setup_data = read_json("tank_setup.json")
    problems = []
    # Objectives first: the other files' unlocks name them (M20).
    objective_ids = check_objectives_file(objectives_data, problems)
    species_ids = check_species_file(species_data, problems, objective_ids)
    media_ids = check_media_file(media_data, problems, objective_ids)
    filter_ids = check_filter_file(filter_data, problems, media_ids, objective_ids)
    scape_ids = check_scape_file(scape_data, problems, objective_ids)
    equipment_ids = check_equipment_file(equipment_data, problems, objective_ids)
    format_ids = check_tank_formats_file(formats_data, problems, filter_ids, objective_ids)
    check_tank_file(setup_data, problems, species_ids, filter_ids, scape_ids, equipment_ids, format_ids)
    if problems:
        for problem in problems:
            unreal.log_error(f"[AQUARIA]   {problem}")
        raise ImportError_(f"the data files have {len(problems)} problem(s); nothing was changed.")
    unreal.log("[AQUARIA] Data files checked")
    return species_data, media_data, filter_data, scape_data, equipment_data, objectives_data, formats_data, setup_data


# ----------------------------------------------------------------------------- value helpers

def enum_member(enum_type, text):
    return getattr(enum_type, enum_name(text))


def linear_color(values):
    alpha = values[3] if len(values) == 4 else 1.0
    return unreal.LinearColor(float(values[0]), float(values[1]), float(values[2]), float(alpha))


def tolerance(values):
    return unreal.AquariaToleranceRange(min=float(values["min"]), max=float(values["max"]), preferred=float(values["preferred"]))


def vector(values):
    return unreal.Vector(float(values[0]), float(values[1]), float(values[2]))


def same_value(current, new):
    """Value equality for property writes; anything uncomparable counts as changed.

    Structs compare by their exported text (UE's own value serialization), arrays element by
    element: Python's == on wrapped structs is not a dependable value comparison.
    """
    try:
        if isinstance(current, unreal.StructBase) and isinstance(new, unreal.StructBase):
            return type(current) is type(new) and current.export_text() == new.export_text()
        if isinstance(current, (unreal.Array, list, tuple)) and isinstance(new, (unreal.Array, list, tuple)):
            return len(current) == len(new) and all(same_value(a, b) for a, b in zip(current, new))
        if isinstance(current, (unreal.Text, unreal.Name, str)) or isinstance(new, (unreal.Text, unreal.Name, str)):
            return str(current) == str(new)
        if isinstance(current, float) or isinstance(new, float):
            return math.isclose(float(current), float(new), rel_tol=1e-12, abs_tol=1e-12)
        return current == new
    except Exception as error:  # pylint: disable=broad-except
        unreal.log_warning(f"[AQUARIA]   could not compare values ({error}); rewriting")
        return False


def describe(value):
    return value.export_text() if isinstance(value, unreal.StructBase) else repr(value)


def set_properties(obj, values):
    """Sets only the properties whose value differs. Returns the names that changed."""
    changed = []
    for name, value in values.items():
        current = obj.get_editor_property(name)
        if not same_value(current, value):
            unreal.log(f"[AQUARIA]   {obj.get_name()}.{name}: {describe(current)} -> {describe(value)}")
            obj.set_editor_property(name, value)
            changed.append(name)
    return changed


class Staged:
    """An asset (or the tank) with the changes applied in memory, waiting for validation."""

    def __init__(self, obj, created, changed):
        self.obj = obj
        self.created = created
        self.changed = changed


def get_or_create_asset(asset_name, package_path, asset_class):
    path = f"{package_path}/{asset_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(asset, asset_class):
            raise ImportError_(f"{path} exists but is a {type(asset).__name__}, not a {asset_class.__name__}.")
        return asset, False
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(asset_name, package_path, asset_class, unreal.DataAssetFactory())
    if asset is None:
        raise ImportError_(f"Could not create {path}.")
    return asset, True


# ----------------------------------------------------------------------------- stage 2: map and tank

def open_map_and_find_tank(setup_data):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    map_path = setup_data["map"]
    if not levels.load_level(map_path):
        raise ImportError_(f"Could not load {map_path}.")

    label = setup_data["actor_label"]
    tanks = [actor for actor in actors.get_all_level_actors() if isinstance(actor, unreal.AquariaTankActor)]
    if not tanks:
        tank = actors.spawn_actor_from_class(unreal.AquariaTankActor, vector(setup_data["location_cm"]),
                                             unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(setup_data["yaw_deg"])))
        if tank is None:
            raise ImportError_("Could not spawn the aquarium actor.")
        return tank, True
    if len(tanks) == 1:
        return tanks[0], False
    labelled = [actor for actor in tanks if actor.get_actor_label() == label]
    if len(labelled) != 1:
        raise ImportError_(f"{map_path} has {len(tanks)} aquarium actors and none (or several) labelled '{label}'.")
    return labelled[0], False


# ----------------------------------------------------------------------------- stage 3: species and filters

def apply_species(entry):
    asset, created = get_or_create_asset(entry["asset_name"], SPECIES_PATH, unreal.AquariaSpeciesDefinition)
    movement = entry["movement"]
    animation = entry["animation"]
    visual = entry["visual"]
    sim = unreal.AquariaSpeciesSimSpec(
        adult_body_mass_g=float(entry["adult_body_mass_g"]),
        temperature_c=tolerance(entry["temperature_c"]),
        ph=tolerance(entry["ph"]))
    changed = set_properties(asset, {
        "species_id": unreal.Name(entry["id"]),
        "common_name": entry["common_name"],
        "scientific_name": entry["scientific_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "source_notes": entry["source_notes"],
        "water_type": enum_member(unreal.AquariaWaterType, entry["water_type"]),
        "adult_length_cm": float(entry["adult_length_cm"]),
        "sim": sim,
        "diet": enum_member(unreal.AquariaDiet, entry["diet"]),
        "temperament": enum_member(unreal.AquariaTemperament, entry["temperament"]),
        "social_group_minimum": int(entry["social_group_minimum"]),
        "care_difficulty": enum_member(unreal.AquariaCareDifficulty, entry["care_difficulty"]),
        "habitat": entry["habitat"],
        "care_notes": entry["care_notes"],
        "unlock": unlock_rule(entry["unlock"]),
        "price_coins": int(entry["price_coins"]),
        "cruise_speed_cm_per_sec": float(movement["cruise_speed_cm_per_s"]),
        "max_speed_cm_per_sec": float(movement["max_speed_cm_per_s"]),
        "turn_rate_deg_per_sec": float(movement["turn_rate_deg_per_s"]),
        "schooling_weight": float(movement["schooling_weight"]),
        "swim_height_min_fraction": float(movement["swim_height_min_fraction"]),
        "swim_height_max_fraction": float(movement["swim_height_max_fraction"]),
        "wander_radius_cm": float(movement["wander_radius_cm"]),
        "hover_tendency": float(movement["hover_tendency"]),
        "feeds_from_substrate": bool(movement["feeds_from_substrate"]),
        "tail_beat_hz": float(animation["tail_beat_hz"]),
        "tail_swing_deg": float(animation["tail_swing_deg"]),
        "body_color": linear_color(visual["body_color"]),
        "fin_color": linear_color(visual["fin_color"]),
        "body_height_ratio": float(visual["body_height_ratio"]),
        "body_width_ratio": float(visual["body_width_ratio"]),
        "mesh": unreal.EditorAssetLibrary.load_asset(fish_mesh_path(visual["mesh"])) if visual["mesh"] is not None else None,
    })
    return Staged(asset, created, changed)


def unlock_rule(unlock):
    """An entry's unlock (M20) as the definitions' FAquariaUnlockRule."""
    return unreal.AquariaUnlockRule(
        min_reputation=float(unlock["min_reputation"]),
        required_objectives=[unreal.Name(objective) for objective in unlock["objectives"]])


def apply_species_catalog(asset_name, species):
    asset, created = get_or_create_asset(asset_name, SPECIES_PATH, unreal.AquariaSpeciesCatalog)
    changed = set_properties(asset, {"species": species})
    return Staged(asset, created, changed)


def media_spec(entry):
    """The simulation values of a filter_media.json entry."""
    return unreal.AquariaMediaSlotSpec(
        media_id=unreal.Name(entry["id"]),
        process=enum_member(unreal.AquariaFilterProcess, entry["process"]),
        debris_capacity_mg=float(entry["debris_capacity_mg"]),
        capture_efficiency=float(entry["capture_efficiency"]),
        bio_capacity_mg_n_per_day=float(entry["bio_capacity_mg_n_per_day"]),
        chemical_target=enum_member(unreal.AquariaChemicalTarget, entry["chemical_target"]),
        chemical_capacity=float(entry["chemical_capacity_mg"]),
        chemical_efficiency=float(entry["chemical_efficiency"]))


def apply_medium(entry):
    asset, created = get_or_create_asset(entry["asset_name"], MEDIA_PATH, unreal.AquariaFilterMediaDefinition)
    changed = set_properties(asset, {
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "description": entry["description"],
        "care_notes": entry["care_notes"],
        "spec": media_spec(entry),
        "price_coins": int(entry["price_coins"]),
        "unlock": unlock_rule(entry["unlock"]),
    })
    return Staged(asset, created, changed)


def apply_media_catalog(asset_name, media):
    asset, created = get_or_create_asset(asset_name, MEDIA_PATH, unreal.AquariaFilterMediaCatalog)
    changed = set_properties(asset, {"media": media})
    return Staged(asset, created, changed)


def apply_filter(entry, media_entries_by_id):
    asset, created = get_or_create_asset(entry["asset_name"], FILTER_PATH, unreal.AquariaFilterModelDefinition)
    slots = [media_spec(media_entries_by_id[media_id]) for media_id in entry["media_slots"]]
    spec = unreal.AquariaFilterModelSpec(
        model_id=unreal.Name(entry["id"]),
        nominal_flow_lph=float(entry["nominal_flow_lph"]),
        power_w=float(entry["power_w"]),
        rated_tank_volume_l=float(entry["rated_tank_volume_l"]),
        media_resistance_factor=float(entry["media_resistance_factor"]),
        surface_agitation=float(entry["surface_agitation"]),
        air_lift_water_per_air=float(entry["air_lift_water_per_air"]),
        pump_life_hours=float(entry["pump_life_hours"]),
        media_slots=slots)
    footprint = entry["footprint_cm"]
    changed = set_properties(asset, {
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "source_notes": entry["source_notes"],
        "filter_type": enum_member(unreal.AquariaFilterType, entry["type"]),
        "spec": spec,
        "footprint_cm": unreal.Vector(float(footprint["depth"]), float(footprint["width"]), float(footprint["height"])),
        "intake_pipe_radius_cm": float(entry["intake_pipe_radius_cm"]),
        "outlet_pipe_radius_cm": float(entry["outlet_pipe_radius_cm"]),
        "body_color": linear_color(entry["body_color"]),
        "maintenance_notes": entry["maintenance_notes"],
        "price_coins": int(entry["price_coins"]),
        "service_coins": int(entry["service_coins"]),
        "unlock": unlock_rule(entry["unlock"]),
    })
    return Staged(asset, created, changed)


def apply_scape_item(entry):
    asset, created = get_or_create_asset(entry["asset_name"], SCAPE_PATH, unreal.AquariaScapeItemDefinition)
    size = entry["base_size_cm"]
    changed = set_properties(asset, {
        "item_id": unreal.Name(entry["id"]),
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "category": enum_member(unreal.AquariaScapeCategory, entry["category"]),
        "description": entry["description"],
        "plant_zone": enum_member(unreal.AquariaPlantZone, entry["plant_zone"]),
        "shape": enum_member(unreal.AquariaScapeShape, entry["shape"]),
        "base_size_cm": unreal.Vector(float(size["depth"]), float(size["width"]), float(size["height"])),
        "min_scale": float(entry["min_scale"]),
        "max_scale": float(entry["max_scale"]),
        "sink_fraction": float(entry["sink_fraction"]),
        "tannin_mg": float(entry["tannin_mg"]),
        "tannin_release_per_day": float(entry["tannin_release_per_day"]),
        "color": linear_color(entry["color"]),
        "meshes": [unreal.EditorAssetLibrary.load_asset(scape_mesh_path(name)) for name in entry["meshes"]],
        "plant_spec": plant_spec(entry.get("plant")),
        "unlock": unlock_rule(entry["unlock"]),
    })
    return Staged(asset, created, changed)


def plant_spec(plant):
    """The plant spec of a plant entry; the default spec (unused) for other items."""
    if plant is None:
        return unreal.AquariaPlantSpec()
    return unreal.AquariaPlantSpec(
        full_dry_mass_mg=float(plant["full_dry_mass_mg"]),
        max_growth_per_day=float(plant["max_growth_per_day"]),
        light_half_saturation=float(plant["light_half_saturation"]),
        nitrogen_fraction=float(plant["nitrogen_fraction"]),
        min_temperature_c=float(plant["temperature_c"]["min"]),
        max_temperature_c=float(plant["temperature_c"]["max"]))


def apply_heater(entry):
    asset, created = get_or_create_asset(entry["asset_name"], EQUIPMENT_PATH, unreal.AquariaHeaterDefinition)
    heater = entry["heater"]
    spec = unreal.AquariaHeaterSpec(
        model_id=unreal.Name(entry["id"]),
        power_w=float(heater["power_w"]),
        min_setpoint_c=float(heater["min_setpoint_c"]),
        max_setpoint_c=float(heater["max_setpoint_c"]),
        thermostat_band_c=float(heater["thermostat_band_c"]),
        life_hours=float(heater["life_hours"]))
    changed = set_properties(asset, {
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "description": entry["description"],
        "care_notes": entry["care_notes"],
        "min_tank_volume_l": float(entry["min_tank_volume_l"]),
        "max_tank_volume_l": float(entry["max_tank_volume_l"]),
        "price_coins": int(entry["price_coins"]),
        "service_coins": int(entry["service_coins"]),
        "unlock": unlock_rule(entry["unlock"]),
        "spec": spec,
        "default_setpoint_c": float(heater["default_setpoint_c"]),
        "length_cm": float(heater["length_cm"]),
        "diameter_cm": float(heater["diameter_cm"]),
        "body_color": linear_color(entry["body_color"]),
    })
    return Staged(asset, created, changed)


def apply_light(entry):
    asset, created = get_or_create_asset(entry["asset_name"], EQUIPMENT_PATH, unreal.AquariaLightDefinition)
    light = entry["light"]
    spec = unreal.AquariaLightSpec(
        model_id=unreal.Name(entry["id"]),
        power_w=float(light["power_w"]),
        intensity=float(light["intensity"]))
    changed = set_properties(asset, {
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "description": entry["description"],
        "care_notes": entry["care_notes"],
        "min_tank_volume_l": float(entry["min_tank_volume_l"]),
        "max_tank_volume_l": float(entry["max_tank_volume_l"]),
        "price_coins": int(entry["price_coins"]),
        "service_coins": int(entry["service_coins"]),
        "unlock": unlock_rule(entry["unlock"]),
        "spec": spec,
        "default_on_hour": float(light["default_on_hour"]),
        "default_off_hour": float(light["default_off_hour"]),
        "length_cm": float(light["length_cm"]),
        "light_color": linear_color(light["light_color"]),
        "body_color": linear_color(entry["body_color"]),
    })
    return Staged(asset, created, changed)


def apply_air_pump(entry):
    asset, created = get_or_create_asset(entry["asset_name"], EQUIPMENT_PATH, unreal.AquariaAirPumpDefinition)
    air_pump = entry["air_pump"]
    spec = unreal.AquariaAirPumpSpec(
        model_id=unreal.Name(entry["id"]),
        power_w=float(air_pump["power_w"]),
        airflow_lph=float(air_pump["airflow_lph"]),
        life_hours=float(air_pump["life_hours"]))
    changed = set_properties(asset, {
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "description": entry["description"],
        "care_notes": entry["care_notes"],
        "min_tank_volume_l": float(entry["min_tank_volume_l"]),
        "max_tank_volume_l": float(entry["max_tank_volume_l"]),
        "price_coins": int(entry["price_coins"]),
        "service_coins": int(entry["service_coins"]),
        "unlock": unlock_rule(entry["unlock"]),
        "spec": spec,
        "default_mode": enum_member(unreal.AquariaAirPumpMode, air_pump["default_mode"]),
        "stone_length_cm": float(air_pump["stone_length_cm"]),
        "body_color": linear_color(entry["body_color"]),
    })
    return Staged(asset, created, changed)


def apply_feeder(entry):
    asset, created = get_or_create_asset(entry["asset_name"], EQUIPMENT_PATH, unreal.AquariaFeederDefinition)
    feeder = entry["feeder"]
    spec = unreal.AquariaFeederSpec(
        model_id=unreal.Name(entry["id"]),
        hopper_capacity_mg=float(feeder["hopper_capacity_mg"]),
        min_portion_mg=float(feeder["min_portion_mg"]),
        max_portion_mg=float(feeder["max_portion_mg"]),
        max_feedings_per_day=int(feeder["max_feedings_per_day"]),
        life_feedings=int(feeder["life_feedings"]))
    changed = set_properties(asset, {
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "description": entry["description"],
        "care_notes": entry["care_notes"],
        "min_tank_volume_l": float(entry["min_tank_volume_l"]),
        "max_tank_volume_l": float(entry["max_tank_volume_l"]),
        "price_coins": int(entry["price_coins"]),
        "service_coins": int(entry["service_coins"]),
        "unlock": unlock_rule(entry["unlock"]),
        "spec": spec,
        "default_feeding_hours": [float(hour) for hour in feeder["default_feeding_hours"]],
        "default_portion_mg": float(feeder["default_portion_mg"]),
        "drum_diameter_cm": float(feeder["drum_diameter_cm"]),
        "drum_length_cm": float(feeder["drum_length_cm"]),
        "body_color": linear_color(entry["body_color"]),
    })
    return Staged(asset, created, changed)


APPLY_EQUIPMENT = {"heater": apply_heater, "light": apply_light, "air_pump": apply_air_pump, "feeder": apply_feeder}


def apply_equipment_catalog(asset_name, equipment, filters, supplies):
    asset, created = get_or_create_asset(asset_name, EQUIPMENT_PATH, unreal.AquariaEquipmentCatalog)
    changed = set_properties(asset, {
        "equipment": equipment,
        "filters": filters,
        "food_coins_per_gram": float(supplies["food_coins_per_g"]),
        "buffer_dose_coins": int(supplies["buffer_dose_coins"]),
    })
    return Staged(asset, created, changed)


def apply_objective(entry):
    asset, created = get_or_create_asset(entry["asset_name"], OBJECTIVES_PATH, unreal.AquariaObjectiveDefinition)
    condition = entry["condition"]
    reward = entry["reward"]
    spec = unreal.AquariaObjectiveSpec(
        objective_id=unreal.Name(entry["id"]),
        kind=enum_member(unreal.AquariaObjectiveKind, entry["kind"]),
        requires=[unreal.Name(required) for required in entry["requires"]],
        reward_coins=int(reward["coins"]),
        reward_reputation=float(reward["reputation"]),
        reward_label=reward["label"])
    # Only the values its kind uses are in the file (check_objectives_file); the others stay 0.
    for key, value in condition.items():
        spec.set_editor_property(key, int(value) if key in OBJECTIVE_INTEGER_FIELDS else float(value))
    changed = set_properties(asset, {
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "description": entry["description"],
        "hint": entry["hint"],
        "spec": spec,
    })
    return Staged(asset, created, changed)


def apply_objective_catalog(asset_name, objectives):
    asset, created = get_or_create_asset(asset_name, OBJECTIVES_PATH, unreal.AquariaObjectiveCatalog)
    changed = set_properties(asset, {"objectives": objectives})
    return Staged(asset, created, changed)


def apply_scape_catalog(asset_name, items):
    asset, created = get_or_create_asset(asset_name, SCAPE_PATH, unreal.AquariaScapeCatalog)
    changed = set_properties(asset, {"items": items})
    return Staged(asset, created, changed)


def tank_geometry(geometry_data):
    return unreal.AquariaTankGeometry(
        interior_width_cm=float(geometry_data["interior_width_cm"]),
        interior_depth_cm=float(geometry_data["interior_depth_cm"]),
        interior_height_cm=float(geometry_data["interior_height_cm"]),
        water_level_cm=float(geometry_data["water_level_cm"]),
        substrate_depth_cm=float(geometry_data["substrate_depth_cm"]),
        glass_thickness_cm=float(geometry_data["glass_thickness_cm"]),
        stand_height_cm=float(geometry_data["stand_height_cm"]))


def apply_tank_format(entry, filters_by_id):
    asset, created = get_or_create_asset(entry["asset_name"], TANKS_PATH, unreal.AquariaTankFormatDefinition)
    changed = set_properties(asset, {
        "format_id": unreal.Name(entry["id"]),
        "display_name": entry["display_name"],
        "data_status": enum_member(unreal.AquariaDataStatus, entry["data_status"]),
        "description": entry["description"],
        "care_notes": entry["care_notes"],
        "geometry": tank_geometry(entry["geometry"]),
        "starter_filter": filters_by_id[entry["starter_filter"]],
        "price_coins": int(entry["price_coins"]),
        "unlock": unlock_rule(entry["unlock"]),
    })
    return Staged(asset, created, changed)


def apply_tank_format_catalog(asset_name, formats):
    asset, created = get_or_create_asset(asset_name, TANKS_PATH, unreal.AquariaTankFormatCatalog)
    changed = set_properties(asset, {"formats": formats})
    return Staged(asset, created, changed)


# ----------------------------------------------------------------------------- stage 4: the tank

def apply_tank(tank, created, setup_data, species_by_id, filters_by_id, scape_by_id, catalog, media_catalog, equipment_by_id,
               equipment_catalog, objective_catalog, species_catalog, formats_by_id, format_entries_by_id, format_catalog):
    changed = []
    label = setup_data["actor_label"]
    location = vector(setup_data["location_cm"])
    rotation = unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(setup_data["yaw_deg"]))
    if tank.get_actor_label() != label:
        tank.set_actor_label(label)
        changed.append("label")
    if not tank.get_actor_location().is_near_equal(location, 1e-3):
        tank.set_actor_location(location, False, False)
        changed.append("location")
    if not tank.get_actor_rotation().is_near_equal(rotation, 1e-3):
        tank.set_actor_rotation(rotation, False)
        changed.append("rotation")

    wanted_id = setup_data["tank_id"].upper()
    # TankId is not an editable property (see AAquariaTankActor::TankId); read it through GetTankId.
    if tank.get_tank_id().to_string().upper() != wanted_id:
        guid, parsed = unreal.GuidLibrary.parse_string_to_guid(wanted_id)
        if not parsed or not tank.assign_tank_id_from_data(guid):
            raise ImportError_(f"Could not give the aquarium the tank_id {wanted_id} (see the log).")
        changed.append("tank_id")

    # The tank's size is its format's (M23).
    geometry = tank_geometry(format_entries_by_id[setup_data["format"]]["geometry"])
    stocking = [unreal.AquariaStockingEntry(species=species_by_id[entry["species"]], count=int(entry["count"]))
                for entry in setup_data["stocking"]]
    scape = [unreal.AquariaScapePlacement(item=scape_by_id[placement["item"]],
                                          position_cm=unreal.Vector2D(float(placement["position_cm"][0]), float(placement["position_cm"][1])),
                                          yaw_deg=float(placement["yaw_deg"]), scale=float(placement["scale"]))
             for placement in setup_data["scape"]]
    room_data = setup_data["room"]
    room = unreal.AquariaRoomClimate(
        mean_temperature_c=float(room_data["mean_temperature_c"]),
        daily_swing_c=float(room_data["daily_swing_c"]),
        warmest_hour=float(room_data["warmest_hour"]))
    heater_data = setup_data["heater"]
    light_data = setup_data["light"]
    air_pump_data = setup_data["air_pump"]
    feeder_data = setup_data["feeder"]
    setup = unreal.AquariaTankSetup(
        geometry=geometry,
        temperature_c=float(setup_data["water"]["temperature_c"]),
        room=room,
        heater_model=equipment_by_id[heater_data["model"]] if heater_data is not None else None,
        heater_setpoint_c=float(heater_data["setpoint_c"]) if heater_data is not None else 25.0,
        equipment_catalog=equipment_catalog,
        objective_catalog=objective_catalog,
        species_catalog=species_catalog,
        light_model=equipment_by_id[light_data["model"]] if light_data is not None else None,
        light_on_hour=float(light_data["on_hour"]) if light_data is not None else 10.0,
        light_off_hour=float(light_data["off_hour"]) if light_data is not None else 20.0,
        air_pump_model=equipment_by_id[air_pump_data["model"]] if air_pump_data is not None else None,
        air_pump_mode=enum_member(unreal.AquariaAirPumpMode, air_pump_data["mode"]) if air_pump_data is not None else unreal.AquariaAirPumpMode.OFF,
        feeder_model=equipment_by_id[feeder_data["model"]] if feeder_data is not None else None,
        feeder_powered=bool(feeder_data["powered"]) if feeder_data is not None else False,
        ph=float(setup_data["water"]["ph"]),
        kh_dkh=float(setup_data["water"]["kh_dkh"]),
        initial_aob_maturity=float(setup_data["filter_start"]["initial_aob_maturity"]),
        initial_nob_maturity=float(setup_data["filter_start"]["initial_nob_maturity"]),
        initial_hunger=float(setup_data["initial_hunger"]),
        initial_plant_fullness=float(setup_data["initial_plant_fullness"]),
        initial_tannin_fraction=float(setup_data["initial_tannin_fraction"]),
        media_catalog=media_catalog,
        stocking=stocking,
        scape_catalog=catalog,
        scape=scape,
        tank_format=formats_by_id[setup_data["format"]],
        tank_format_catalog=format_catalog)
    changed += set_properties(tank, {"setup": setup})

    filter_component = tank.get_editor_property("filter")
    if filter_component is None:
        raise ImportError_("The aquarium actor has no filter component.")
    changed += ["filter." + name for name in set_properties(filter_component, {"filter_model": filters_by_id[setup_data["filter_model"]]})]
    return Staged(tank, created, changed)


# ----------------------------------------------------------------------------- stages 5 and 6: validate, save

def validate(staged_objects):
    """Stage 5: runs the editor's data validation on everything; raises if anything is invalid."""
    validator = unreal.get_editor_subsystem(unreal.EditorValidatorSubsystem)
    invalid = []
    for staged in staged_objects:
        obj = staged.obj
        result, errors, warnings = validator.is_object_valid(obj, unreal.DataValidationUsecase.SCRIPT)
        for warning in warnings:
            unreal.log_warning(f"[AQUARIA]   {obj.get_name()}: {warning}")
        for error in errors:
            unreal.log_error(f"[AQUARIA]   {obj.get_name()}: {error}")
        if result == unreal.DataValidationResult.INVALID:
            invalid.append(obj.get_path_name())
        elif result != unreal.DataValidationResult.VALID:
            unreal.log_warning(f"[AQUARIA]   {obj.get_name()}: data validation returned {result}")
    if invalid:
        raise ImportError_(f"data validation failed for {', '.join(invalid)}; nothing was saved.")


def describe_change(staged):
    return "created" if staged.created else "updated (" + ", ".join(staged.changed) + ")"


def save_assets(staged_assets):
    for staged in staged_assets:
        asset = staged.obj
        if staged.created or staged.changed:
            if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
                raise ImportError_(f"Could not save {asset.get_path_name()}.")
            unreal.log(f"[AQUARIA] {asset.get_path_name()} {describe_change(staged)}")
        else:
            unreal.log(f"[AQUARIA] {asset.get_path_name()} unchanged")


def save_map(staged_tank, setup_data):
    tank = staged_tank.obj
    map_path = setup_data["map"]
    label = setup_data["actor_label"]
    tank_id = tank.get_tank_id().to_string()
    if staged_tank.created or staged_tank.changed:
        if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level():
            raise ImportError_(f"Could not save {map_path}.")
        unreal.log(f"[AQUARIA] {map_path}: aquarium '{label}' {describe_change(staged_tank)}; TankId {tank_id}")
    else:
        unreal.log(f"[AQUARIA] {map_path}: aquarium '{label}' unchanged; TankId {tank_id}")


def import_content():
    species_data, media_data, filter_data, scape_data, equipment_data, objectives_data, formats_data, setup_data = read_and_check_data()
    tank, tank_created = open_map_and_find_tank(setup_data)

    species_by_id = {}
    staged_assets = []
    for entry in species_data["species"]:
        staged = apply_species(entry)
        species_by_id[entry["id"]] = staged.obj
        staged_assets.append(staged)
    staged_species_catalog = apply_species_catalog(species_data["catalog_asset_name"], [species_by_id[entry["id"]] for entry in species_data["species"]])
    staged_assets.append(staged_species_catalog)
    media_by_id = {}
    for entry in media_data["media"]:
        staged = apply_medium(entry)
        media_by_id[entry["id"]] = staged.obj
        staged_assets.append(staged)
    staged_media_catalog = apply_media_catalog(media_data["catalog_asset_name"], [media_by_id[entry["id"]] for entry in media_data["media"]])
    staged_assets.append(staged_media_catalog)
    media_entries_by_id = {entry["id"]: entry for entry in media_data["media"]}
    filters_by_id = {}
    for entry in filter_data["filters"]:
        staged = apply_filter(entry, media_entries_by_id)
        filters_by_id[entry["id"]] = staged.obj
        staged_assets.append(staged)
    scape_by_id = {}
    for entry in scape_data["items"]:
        staged = apply_scape_item(entry)
        scape_by_id[entry["id"]] = staged.obj
        staged_assets.append(staged)
    staged_catalog = apply_scape_catalog(scape_data["catalog_asset_name"], [scape_by_id[entry["id"]] for entry in scape_data["items"]])
    staged_assets.append(staged_catalog)
    equipment_by_id = {}
    for entry in equipment_data["equipment"]:
        staged = APPLY_EQUIPMENT[entry["kind"]](entry)  # check_equipment_file accepted only these kinds
        equipment_by_id[entry["id"]] = staged.obj
        staged_assets.append(staged)
    staged_equipment_catalog = apply_equipment_catalog(equipment_data["catalog_asset_name"],
                                                       [equipment_by_id[entry["id"]] for entry in equipment_data["equipment"]],
                                                       [filters_by_id[entry["id"]] for entry in filter_data["filters"]],
                                                       equipment_data["supplies"])
    staged_assets.append(staged_equipment_catalog)
    objectives_by_id = {}
    for entry in objectives_data["objectives"]:
        staged = apply_objective(entry)
        objectives_by_id[entry["id"]] = staged.obj
        staged_assets.append(staged)
    staged_objective_catalog = apply_objective_catalog(objectives_data["catalog_asset_name"],
                                                       [objectives_by_id[entry["id"]] for entry in objectives_data["objectives"]])
    staged_assets.append(staged_objective_catalog)
    formats_by_id = {}
    for entry in formats_data["formats"]:
        staged = apply_tank_format(entry, filters_by_id)
        formats_by_id[entry["id"]] = staged.obj
        staged_assets.append(staged)
    staged_format_catalog = apply_tank_format_catalog(formats_data["catalog_asset_name"],
                                                      [formats_by_id[entry["id"]] for entry in formats_data["formats"]])
    staged_assets.append(staged_format_catalog)
    staged_tank = apply_tank(tank, tank_created, setup_data, species_by_id, filters_by_id, scape_by_id, staged_catalog.obj,
                             staged_media_catalog.obj, equipment_by_id, staged_equipment_catalog.obj, staged_objective_catalog.obj,
                             staged_species_catalog.obj, formats_by_id, {entry["id"]: entry for entry in formats_data["formats"]},
                             staged_format_catalog.obj)

    validate(staged_assets + [staged_tank])
    save_assets(staged_assets)
    save_map(staged_tank, setup_data)


try:
    import_content()
    unreal.log("[AQUARIA] ImportContent OK")
except Exception as error:  # pylint: disable=broad-except
    unreal.log_error(f"[AQUARIA] ImportContent FAILED: {error}")
finally:
    unreal.SystemLibrary.quit_editor()

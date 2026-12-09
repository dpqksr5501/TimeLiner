"""Read the source GASP ground Chooser and inventory target assets without saving packages."""

import json
import os
import re
from pathlib import Path

import unreal

SOURCE_CHOOSER = (
    "/Game/Characters/UEFN_Mannequin/Animations/ExperimentalStateMachineData/"
    "CHT_MoverCharacterAnimations_PoseMatch"
)
GAITS = ("Walk", "Run", "Sprint")
ROUTING_TABLES = (
    "Locomotion Loops", "Locomotion Transitions", "Idle Transitions",
)
SELECTION_TABLES = (
    "Stand Stops",
    "Stand Turn In Place",
    *(f"{gait} Loops" for gait in GAITS),
    *(f"{gait} {direction} Loco Transitions" for gait in ("Walk", "Run")
      for direction in ("F", "B", "LL", "RL")),
    "Sprint Loco Transitions",
)
CANDIDATE_PACKAGE = re.compile(
    r"""AnimAsset="[^"]*?'(/Game/[^'."]+)\.[^'"]+'" """
    .strip()
)


def export_tables(root):
    package_prefix = root.get_path_name().split(".", 1)[0] + "."
    names = (*ROUTING_TABLES, *SELECTION_TABLES)
    tables = {}
    for table in unreal.ObjectIterator(unreal.ChooserTable):
        path = table.get_path_name()
        name = path.rsplit(":", 1)[-1].rsplit(".", 1)[-1]
        if not path.startswith(package_prefix) or name not in names:
            continue
        if name in tables:
            raise RuntimeError(f"Multiple nested Choosers named {name}")
        tables[name] = [column.export_text() for column in table.get_editor_property("columns_structs")]

    missing = set(names) - tables.keys()
    if missing:
        raise RuntimeError(f"Missing source Choosers: {sorted(missing)}")
    return {name: tables[name] for name in names}


def find_candidates(columns):
    return sorted({
        candidate
        for column in columns
        if column.startswith("/Script/PoseSearch.PoseSearchColumn(")
        for candidate in CANDIDATE_PACKAGE.findall(column)
    })


def inventory_target_candidates(source, target_content):
    name = source.rsplit("/", 1)[-1]
    match = re.fullmatch(r"M_Relaxed_(Walk|Run|Sprint)_(.+)", name)
    if not match:
        return {}
    gait, suffix = match.groups()
    candidates = {}
    for style in ("Relaxed", "Neutral"):
        package = f"/Game/Locomotion/Ground/{style}/{gait}/A_{gait}_{suffix}"
        relative = package.removeprefix("/Game/") + ".uasset"
        if (target_content / relative).is_file():
            candidates[style] = package
    return candidates


def main():
    target = Path(os.environ["SW_GASP_GROUND_TARGET"]).resolve(strict=True)
    output = Path(os.environ["SW_GASP_GROUND_REPORT"]).resolve()
    source_project = Path(unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.get_project_file_path())).resolve()
    if source_project.name != "GameAnimationSample.uproject":
        raise RuntimeError(f"Expected the source Game Animation Sample project, got {source_project}")
    if not (target / "ArtisticSW2026.uproject").is_file():
        raise RuntimeError(f"Expected an ArtisticSW2026 project directory, got {target}")

    chooser = unreal.load_asset(SOURCE_CHOOSER)
    if not isinstance(chooser, unreal.ChooserTable):
        raise RuntimeError(f"Unable to load {SOURCE_CHOOSER}")
    tables = export_tables(chooser)
    asset_inventory = {}
    for name in SELECTION_TABLES:
        candidates = find_candidates(tables[name])
        if name != "Stand Turn In Place" and not candidates:
            raise RuntimeError(f"No Pose Search candidate packages found in {name}")
        asset_inventory[name] = {
            package: inventory_target_candidates(package, target / "Content")
            for package in candidates
        }

    report = {
        "engine_version": unreal.SystemLibrary.get_engine_version(),
        "source_chooser": SOURCE_CHOOSER,
        "routing_columns": {name: tables[name] for name in ROUTING_TABLES},
        "selection_columns": {name: tables[name] for name in SELECTION_TABLES},
        "pose_search_candidate_inventory": asset_inventory,
    }
    with output.open("x", encoding="utf-8") as handle:
        json.dump(report, handle, ensure_ascii=False, indent=2)
    unreal.log(f"SW_GASP_GROUND_CONTRACT {len(SELECTION_TABLES)} selection tables, {output}")


if __name__ == "__main__":
    main()

"""Author source-to-destination gait routes using the existing ground Chooser and clips."""

import hashlib
import json
import os
import shutil
from pathlib import Path

import unreal as u

CHOOSER = "/Game/Locomotion/Ground/CHT_GroundDatabases"
STYLES = ("Neutral", "Relaxed")
GAITS = ("Walk", "Run", "Sprint")

def query(style, gait, phase, source=None):
    value = u.SWGroundLocomotionQuery(
        style=getattr(u.SWGroundLocomotionStyle, style.upper()),
        gait=getattr(u.SWPlayerGait, gait.upper()),
        phase=getattr(u.SWGroundLocomotionPhase, phase),
    )
    if source is not None:
        value.set_editor_property("source_gait", getattr(u.SWGroundSourceGait, source.upper()))
    return value

def select(chooser, key):
    return u.SWGroundLocomotionLibrary.select_database(chooser, key)

def clips(database):
    return [database.get_animation_asset(i) for i in range(database.get_num_animation_assets())]

def main():
    content = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_content_dir())).resolve()
    project = content.parent
    if not (project / "ArtisticSW2026.uproject").is_file():
        raise RuntimeError(f"Unexpected project content: {content}")
    output = Path(os.environ["SW_GROUND_GAIT_ROUTE_REPORT"]).resolve()
    if output.exists():
        raise RuntimeError(f"Report already exists: {output}")

    chooser = u.load_asset(CHOOSER)
    assert isinstance(chooser, u.ChooserTable)
    checks = [
        query(style, gait, phase)
        for style in STYLES for gait in GAITS
        for phase in ("IDLE", "TURN_IN_PLACE", "LOOP", "START", "STOP", "PIVOT", "MOVING_TURN", "GAIT_TRANSITION")
    ]
    before = [select(chooser, key) for key in checks]
    routes = []
    for style in STYLES:
        base = f"/Game/Locomotion/Ground/{style}/Databases"
        for gait in GAITS:
            old = select(chooser, query(style, gait, "GAIT_TRANSITION"))
            assert isinstance(old, u.PoseSearchDatabase), (style, gait)
            schema = old.get_editor_property("schema")
            old_clips = {clip.get_name(): clip for clip in clips(old)}
            for source in GAITS:
                if source == gait:
                    continue
                names = tuple(f"A_Transition_{source}_to_{gait}_{foot}foot" for foot in ("L", "R"))
                expected = [old_clips[name] for name in names]
                path = f"{base}/PSD_{source}_to_{gait}"
                routes.append((style, gait, source, schema, expected, path))

    verify = "-SWVerifyGroundGaitRoutes" in u.SystemLibrary.get_command_line()
    rows = []
    authored = []
    for style, gait, source, schema, expected, path in routes:
        database = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else None
        if database is None and not verify:
            database = u.SWGroundLocomotionAuthoringLibrary.create_ground_database(path, schema, expected)
            assert database and u.EditorAssetLibrary.save_loaded_asset(database, False), path
        assert database and database.get_editor_property("schema") == schema, path
        assert clips(database) == expected, path
        key = query(style, gait, "GAIT_TRANSITION", source)
        rows.append(u.SWGroundDatabaseRow(query=key, database=database))
        authored.append((key, database))

    chooser_file = content / (CHOOSER.removeprefix("/Game/") + ".uasset")
    original_hash = hashlib.sha256(chooser_file.read_bytes()).hexdigest()
    if not verify and any(select(chooser, key) != database for key, database in authored):
        backup = output.with_suffix(".chooser-before.uasset")
        with chooser_file.open("rb") as original, backup.open("xb") as saved:
            shutil.copyfileobj(original, saved)
        assert hashlib.sha256(backup.read_bytes()).hexdigest() == original_hash
        assert u.SWGroundLocomotionAuthoringLibrary.add_ground_gait_transition_databases(chooser, rows)

    assert [select(chooser, key) for key in checks] == before, "A legacy or other ground route changed"
    assert all(select(chooser, key) == database for key, database in authored)
    for style in STYLES:
        for gait in GAITS:
            assert not select(chooser, query(style, gait, "GAIT_TRANSITION", gait))
    if not verify and hashlib.sha256(chooser_file.read_bytes()).hexdigest() == original_hash:
        assert u.EditorAssetLibrary.save_loaded_asset(chooser, True), CHOOSER

    with output.open("x", encoding="utf-8") as handle:
        json.dump({
            "verification_only": verify,
            "legacy_queries_unchanged": len(checks),
            "routes": [
                {"style": style, "source": source, "destination": gait, "database": path,
                 "clips": [clip.get_path_name() for clip in expected]}
                for style, gait, source, _, expected, path in routes
            ],
            "chooser_sha256": hashlib.sha256(chooser_file.read_bytes()).hexdigest(),
        }, handle, indent=2)
    u.log(f"SW_GROUND_GAIT_ROUTES {len(authored)} verified; verify_only={verify}")

if __name__ == "__main__":
    main()

"""Summarize a single DeckContactPIE run. No gameplay verdict is inferred."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import re


FIELDS = re.compile(r"\b(\w+)=(\([^)]*\)|\S+)")
POSITION = re.compile(r"[XYZ]=([-\d.]+)")


def summarize(path, player, ship, base):
    events = Counter()
    player_hits = Counter()
    adjustments = Counter()
    frames = defaultdict(dict)
    push_settings = Counter()
    previous_step = {}
    forward_speeds = defaultdict(dict)
    first_replays = defaultdict(list)
    authority_proposals = {}
    push_ends = defaultdict(list)
    previous = {}
    peak_xy = {}
    impact_depths = []
    status = "incomplete"
    with path.open(encoding="utf-8-sig", errors="replace") as log:
        for line in log:
            if "[DeckContactPIE] ERROR" in line or "[DeckContactPIE] END" in line:
                status = line.partition("[DeckContactPIE] ")[2].strip()
            if "[SWDeck" not in line or f" Player={player} " not in line:
                continue
            data = dict(FIELDS.findall(line))
            if data.get("Event") == "WalkingSpring":
                sf = int(data["ServerFrame"])
                if data["Role"] == "Authority" and data["Resim"] == "0":
                    authority_proposals[sf] = data.get("ProposedXY")
                elif data["Role"] == "Owner" and data["Resim"] == "1" and data.get("FirstResim") == "1":
                    first_replays[sf].append({k: data.get(k) for k in (
                        "HitPush", "PushDecaySteps", "Found", "Restored", "BeforeXY", "AfterXY", "ProposedXY")})
            if "[SWDeckContact]" in line and data["Ship"] == ship:
                target = data["HitActor"]
                if data["Event"] == "Adjustment.Enter":
                    adjustments[target + "." + data["HitComponent"]] += 1
                if data["Event"] == "Impact.Enter" and target == player:
                    key = " ".join(f"{k}={data[k]}" for k in
                                   ("Ordinary", "Commit", "RootMotion", "StartPenetrating"))
                    player_hits[key] += 1
                    impact_depths.append(float(data["Depth"]))
            if "[SWDeckMover]" not in line or not data.get("Base", "").endswith(f".{ship}.{base}"):
                continue
            role, event = data["Role"], data["Event"]
            if event in ("Rollback", "LiftApplied", "LiftBlocked", "LiftRejected", "Finalize"):
                events[f"{role}.{event}"] += 1
            if event == "PostSim" and data["Resim"] == "1":
                events[f"{role}.ResimSteps"] += 1
            if event == "PostSim" and role in ("Authority", "Owner"):
                sf = int(data["ServerFrame"])
                active = data["HitPush"] == "1"
                if active and "FinishMode" in data:
                    push_settings[f"{role} mode={data['FinishMode']} clamp={data['FinishClamp']}"] += 1
                # A rollback can replay the step before expiry. Follow simulation order
                # and retain replayed exits separately from forward exits.
                velocity = tuple(map(float, POSITION.findall(data["Velocity"])))
                if len(velocity) == 3:
                    speed = round(math.hypot(*velocity[:2]), 2)
                    if data["Resim"] == "0":
                        forward_speeds[role][sf] = speed
                    if not active and previous_step.get(role) == (sf - 1, True):
                        push_ends[role].append(dict(server_frame=sf, speed_xy=speed,
                                                    resim=int(data["Resim"]), root_motion=int(data["RootMotion"])))
                previous_step[role] = sf, active
            if event != "Finalize":
                continue
            xyz = tuple(map(float, POSITION.findall(data["CapsuleLocal"])))
            if len(xyz) != 3:
                raise ValueError(f"Invalid local position at frame {data['GFrameCounter']}")
            if data["HitPush"] == "1":
                events[f"{role}.HitPushFinalizes"] += 1
            frame = int(data["GFrameCounter"])
            if role in previous and previous[role][0] + 1 == frame:
                delta = math.dist(previous[role][1][:2], xyz[:2])
                if role not in peak_xy or delta > peak_xy[role]["cm"]:
                    peak_xy[role] = dict(cm=delta, game_frame=frame, hit_push=int(data["HitPush"]))
            previous[role] = frame, xyz
            # Keep the last Finalize for this simulation frame, not the last render tick.
            if int(data["ServerFrame"]) >= 0:
                frames[role][int(data["ServerFrame"])] = xyz

    authority, owner = frames["Authority"], frames["Owner"]
    errors = {f: math.dist(authority[f], owner[f]) for f in authority.keys() & owner.keys()}
    pairs = sorted((error, frame) for frame, error in errors.items())
    # A6 diverged through the fifth step after expiry. Keep the same fixed
    # window for each forward server exit, including sparse Finalize samples.
    for end in push_ends.get("Authority", []):
        if end["resim"]:
            continue
        start = end["server_frame"]
        # Spring events identify the player but do not carry a movement base.
        end["owner_first_replays"] = {
            f: [dict(replay, AuthorityProposedXY=authority_proposals.get(f)) for replay in first_replays[f]]
            for f in range(start + 1, start + 11) if f in first_replays
        }
        end["forward_speed_xy_at_plus_10"] = {
            role: forward_speeds[role].get(start + 10) for role in ("Authority", "Owner")
        }
        end["forward_speed_xy_at_plus_5"] = {
            role: forward_speeds[role].get(start + 5) for role in ("Authority", "Owner")
        }
        for steps in (5, 10):
            window = [(errors[f], f) for f in range(start, start + steps + 1) if f in errors]
            if window:
                peak, frame = max(window)
                end[f"local_xyz_through_plus_{steps}"] = dict(pairs=len(window), max_cm=round(peak, 2),
                                                            max_xy_cm=round(max(math.dist(authority[f][:2], owner[f][:2]) for _, f in window), 3),
                                                            max_z_cm=round(max(abs(authority[f][2] - owner[f][2]) for _, f in window), 3),
                                                            server_frame=frame)
        # A late replay can hide divergence in the original prediction. Compare
        # only matching forward samples for the ten steps following expiry.
        server, client = forward_speeds["Authority"], forward_speeds["Owner"]
        matched = [f for f in range(start + 1, start + 11) if f in server and f in client]
        if matched:
            gap, frame = max((abs(server[f] - client[f]), f) for f in matched)
            end["forward_speed_gap_plus_1_to_10"] = dict(pairs=len(matched), max_cm_s=round(gap, 2),
                                                        server_frame=frame)
    comparison = None
    if pairs:
        peak, sf = pairs[-1]
        # The worst vertical mismatch may occur on a different step from the 3D peak.
        max_z, z_frame = max((abs(authority[f][2] - owner[f][2]), f) for f in errors)
        comparison = dict(pairs=len(pairs), p95_cm=pairs[math.ceil(len(pairs) * .95) - 1][0],
                          max_cm=peak, server_frame=sf,
                          max_abs_z_cm=max_z, max_abs_z_frame=z_frame,
                          xy_at_max_cm=math.dist(authority[sf][:2], owner[sf][:2]),
                          authority_minus_owner_z_at_max_cm=authority[sf][2] - owner[sf][2])
    return dict(log=path.name, run=status, player=player, ship=ship, base=base, events=events,
                hit_push_settings=push_settings, hit_push_exits=push_ends,
                enemy_impacts_with_player=player_hits, max_impact_depth_cm=max(impact_depths, default=None),
                enemy_adjustments=adjustments, peak_local_xy_per_game_frame=peak_xy,
                authority_owner_local_xyz=comparison)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--player", default="BP_Player_Woman_C_0")
    parser.add_argument("--ship", default="BP_ES_Mid_1_C_1")
    parser.add_argument("--base", default="DeckMesh_Simple")
    args = parser.parse_args()
    print(json.dumps(summarize(args.log, args.player, args.ship, args.base), indent=2))

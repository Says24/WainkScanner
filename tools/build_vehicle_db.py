#!/usr/bin/env python3
"""Build-time generator for scripts/lib/ws_vehicle_db.luau.

Reads locally extracted GTA VI 1.0.2.1 vehicle performance metadata and
uiProgressDataset XML and produces a compact numeric Luau table mapping
64-bit MM3-64 model hashes to:
  { speed10, accel10, asphalt10, offroad10, strength10, roadScore, offroadScore }

No raw game files, strings, or archives are copied into the mod package.
"""
from __future__ import annotations

import argparse
import math
import re
from pathlib import Path

DEFAULT_OUT = Path(__file__).resolve().parents[1] / "scripts" / "lib" / "ws_vehicle_db.luau"


def mm3_64(text: str) -> str:
    data = text.lower().replace("\\", "/").encode("utf-8")
    mask = 0xFFFFFFFFFFFFFFFF
    c1, c2 = 0x87C37B91114253D5, 0x4CF5AD432745937F

    def rotl(x: int, r: int) -> int:
        return ((x << r) | (x >> (64 - r))) & mask

    def fmix64(k: int) -> int:
        k ^= k >> 33
        k = (k * 0xFF51AFD7ED558CCD) & mask
        k ^= k >> 33
        k = (k * 0xC4CEB9FE1A85EC53) & mask
        return (k ^ (k >> 33)) & mask

    h1 = h2 = 0
    nblocks = len(data) // 16
    for i in range(nblocks):
        k1 = int.from_bytes(data[i * 16 : i * 16 + 8], "little")
        k2 = int.from_bytes(data[i * 16 + 8 : i * 16 + 16], "little")
        k1 = (rotl((k1 * c1) & mask, 31) * c2) & mask
        h1 = ((rotl(h1 ^ k1, 27) + h2) * 5 + 0x52DCE729) & mask
        k2 = (rotl((k2 * c2) & mask, 33) * c1) & mask
        h2 = ((rotl(h2 ^ k2, 31) + h1) * 5 + 0x38495AB5) & mask

    tail = data[nblocks * 16 :]
    k1 = k2 = 0
    for idx in range(len(tail) - 1, -1, -1):
        if idx >= 8:
            k2 = (k2 << 8) | tail[idx]
        else:
            k1 = (k1 << 8) | tail[idx]
    if len(tail) > 8:
        h2 ^= (rotl((k2 * c2) & mask, 33) * c1) & mask
    if len(tail) > 0:
        h1 ^= (rotl((k1 * c1) & mask, 31) * c2) & mask

    h1 ^= len(data)
    h2 ^= len(data)
    h1 = (h1 + h2) & mask
    h2 = (h2 + h1) & mask
    h1 = fmix64(h1)
    h2 = fmix64(h2)
    return f"{((h1 + h2) & mask):016X}"


def clamp_bar(v: float) -> float:
    c = max(0.0, min(10.0, v))
    return math.floor(c * 10.0 + 1e-6) / 10.0


def parse_meta_base(path: Path) -> dict[str, tuple[float, float, float, float, float, int, int]]:
    out: dict[str, tuple[float, float, float, float, float, int, int]] = {}
    if not path.is_file():
        return out
    txt = path.read_text(encoding="utf-8", errors="replace")
    for key, body in re.findall(r'<Item key="([^"]+)">(.*?)</Item>', txt, re.S):
        rr = re.search(r"<ratingsRoad>(.*?)</ratingsRoad>", body, re.S)
        ro = re.search(r"<ratingsOffroad>(.*?)</ratingsOffroad>", body, re.S)
        st = re.search(r'<fStrengthRating\s+value="([^"]+)"', body)
        if not rr or not ro:
            continue
        rr_d = {k: float(v) for k, v in re.findall(r'<(\w+)\s+value="([^"]+)"', rr.group(1))}
        ro_d = {k: float(v) for k, v in re.findall(r'<(\w+)\s+value="([^"]+)"', ro.group(1))}
        speed = clamp_bar(rr_d.get("fSpeedRating", 0.0) / 100.0)
        accel = clamp_bar(rr_d.get("fAccelerationRating", 0.0) / 100.0)
        asphalt = clamp_bar(rr_d.get("fHandlingRating", 0.0) / 100.0)
        offroad = clamp_bar(ro_d.get("fHandlingRating", 0.0) / 100.0)
        strength = clamp_bar((float(st.group(1)) if st else 0.0) * 10.0)
        road_score = max(0, int(math.floor(rr_d.get("fOverallRating", 0.0))))
        off_score = max(0, int(math.floor(ro_d.get("fOverallRating", 0.0))))
        out[mm3_64(key)] = (speed, accel, asphalt, offroad, strength, road_score, off_score)
    return out


def parse_progress_xml(path: Path) -> dict[str, tuple[float, float, float, float, float, int, int]]:
    out: dict[str, tuple[float, float, float, float, float, int, int]] = {}
    if not path.is_file():
        return out
    txt = path.read_text(encoding="utf-8", errors="replace")
    # Each vehicle block has <DescriptionLabel>VEHICLESPEC_<MODEL>_BASE_SPEC_ITEM_DESC</DescriptionLabel>
    # followed by 5 uiInfoPanelMeterItem blocks and uiInfoPanelRacingClassItem.
    pat = re.compile(
        r"<DescriptionLabel>VEHICLESPEC_([A-Z0-9_]+?)_BASE_SPEC_ITEM_DESC</DescriptionLabel>\s*<ItemSet>(.*?)</ItemSet>",
        re.S,
    )
    for model_upper, block in pat.findall(txt):
        if "PROG_VEHICLES_SPEED" not in block:
            continue
        meters = dict(
            re.findall(
                r"<ItemLabel>(PROG_VEHICLES_[A-Z_]+)</ItemLabel>\s*<CurrentValue\s+value=\"([^\"]+)\"",
                block,
            )
        )
        m_road = re.search(r"<ValueRawText>(\d+)</ValueRawText>", block)
        m_off = re.search(r"<SecondaryValueRawText>(\d+)</SecondaryValueRawText>", block)
        speed = clamp_bar(float(meters.get("PROG_VEHICLES_SPEED", 0.0)))
        accel = clamp_bar(float(meters.get("PROG_VEHICLES_ACCELERATION", 0.0)))
        asphalt = clamp_bar(float(meters.get("PROG_VEHICLES_ASPHALT_HANDLING", 0.0)))
        offroad = clamp_bar(float(meters.get("PROG_VEHICLES_OFFROAD_HANDLING", 0.0)))
        strength = clamp_bar(float(meters.get("PROG_VEHICLES_STRENGTH", 0.0)))
        road_score = int(m_road.group(1)) if m_road else 0
        off_score = int(m_off.group(1)) if m_off else 0
        if road_score == 0 and speed == 0.0 and accel == 0.0:
            continue
        out[mm3_64(model_upper.lower())] = (speed, accel, asphalt, offroad, strength, road_score, off_score)
    return out


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate scripts/lib/ws_vehicle_db.luau from extracted game metadata.")
    parser.add_argument("--meta", type=Path, required=True, help="Path to vehicleratingsandestimatesbase.meta")
    parser.add_argument("--progress-xml", type=Path, required=True, help="Path to uiProgressDataset XML")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help="Output Luau file path")
    args = parser.parse_args()

    prog_db = parse_progress_xml(args.progress_xml)
    meta_db = parse_meta_base(args.meta)
    merged = dict(prog_db)
    merged.update(meta_db)

    out_luau: Path = args.out
    out_luau.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "-- Auto-generated numeric baseline vehicle stats table (MM3-64 -> {s, a, hr, ho, st, road, offroad}).",
        "-- Generated locally by tools/build_vehicle_db.py; pure numeric lookup with zero game assets.",
        "--!strict",
        "",
        "export type VehicleStatsRecord = {",
        "    bars: { number }, -- { speed, accel, asphalt, offroad, strength } in 0..10",
        "    road: number,",
        "    offroad: number,",
        "}",
        "",
        "local RAW: { [string]: { number } } = {",
    ]
    for h in sorted(merged.keys()):
        s, a, hr, ho, st, rr, ro = merged[h]
        lines.append(f'    ["{h}"] = {{ {s:g}, {a:g}, {hr:g}, {ho:g}, {st:g}, {rr}, {ro} }},')
    lines.extend(
        [
            "}",
            "",
            "local M = {}",
            "",
            "M.COUNT = " + str(len(merged)),
            "",
            "function M.normalize_hash(model_hash: any): string?",
            "    if type(model_hash) == \"number\" and model_hash > 0 and model_hash == model_hash then",
            "        return string.format(\"%016X\", math.floor(model_hash))",
            "    end",
            "    if type(model_hash) == \"string\" then",
            "        local s = string.upper(model_hash)",
            "        if string.sub(s, 1, 2) == \"0X\" then",
            "            s = string.sub(s, 3)",
            "        end",
            "        if #s == 16 and string.match(s, \"^[0-9A-F]+$\") then",
            "            return s",
            "        end",
            "    end",
            "    return nil",
            "end",
            "",
            "function M.lookup(model_hash: any): VehicleStatsRecord?",
            "    local key = M.normalize_hash(model_hash)",
            "    if not key then",
            "        return nil",
            "    end",
            "    local row = RAW[key]",
            "    if not row then",
            "        return nil",
            "    end",
            "    return {",
            "        bars = { row[1], row[2], row[3], row[4], row[5] },",
            "        road = row[6],",
            "        offroad = row[7],",
            "    }",
            "end",
            "",
            "return M",
            "",
        ]
    )
    out_luau.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {out_luau.name}: {len(merged)} vehicles (progress={len(prog_db)}, meta={len(meta_db)})")


if __name__ == "__main__":
    main()

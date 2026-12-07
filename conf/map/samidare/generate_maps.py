#!/usr/bin/env python3
"""Convert trip2026 channel CSVs to SAMIDARE maps preserving hexadecimal board IDs."""

import argparse
import csv
import hashlib
import io
from pathlib import Path


DETECTORS = (
    ("recoil-tpc", 60, "recoil"),
    ("beam-tpc-up", 61, "beam"),
    ("beam-tpc-down", 62, "beam"),
    ("ssd", 63, "ssd"),
)


def read_csv(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def generate(source, destination, beam_down_board):
    registry = read_csv(source / "board-ip.csv")
    boards = {}
    for row in registry:
        board = row["board_id"]
        if board in boards:
            raise ValueError(f"Duplicate board: {board}")
        if not 1 <= len(board) <= 10 or any(c not in "0123456789abcdefABCDEF" for c in board):
            raise ValueError(f"Invalid hexadecimal board ID: {board}")
        boards[board] = row
    if beam_down_board not in boards or boards[beam_down_board]["detector_name"] != "beam":
        raise ValueError(f"Unknown beam-down board: {beam_down_board}")

    # Validate every input before writing any output.
    outputs = {}
    hardware = set()
    counts = {}
    for name, category, detector in DETECTORS:
        path = source / f"{name}-tmpl.csv"
        rows = read_csv(path)
        lines = [
            f"# Source: {path.name}",
            f"# SHA256: {hashlib.sha256(path.read_bytes()).hexdigest()}",
            "# Format: SAMIDARE, hexadecimal board ID preserved from CSV",
            "# catid pad_id board_id chip channel",
            "# Board IDs are parsed as hexadecimal integers at runtime",
        ]
        if name == "beam-tpc-down":
            lines.append(f"# Source placeholder YYYYYYYYYY -> {beam_down_board} (confirmed assignment)")
        pads = set()
        for line, row in enumerate(rows, 2):
            board = row["board_id"]
            if name == "beam-tpc-down" and board == "YYYYYYYYYY":
                board = beam_down_board
            if board not in boards:
                raise ValueError(f"{path.name}:{line}: unknown board {board}")
            info = boards[board]
            if info["detector_name"] != detector:
                raise ValueError(f"{path.name}:{line}: detector mismatch for {board}")
            chip, channel, pad = (int(row[key]) for key in ("chip", "channel", "pad_id"))
            if not (0 <= chip < 8 and 0 <= channel < 32 and pad >= 0):
                raise ValueError(f"{path.name}:{line}: invalid chip/channel/pad")
            key = (board, chip, channel)
            if key in hardware or pad in pads:
                raise ValueError(f"{path.name}:{line}: duplicate channel or pad")
            hardware.add(key)
            pads.add(pad)
            lines.append(f"{category}\t{pad}\t{board}\t{chip}\t{channel}")
        outputs[f"{name}.map"] = "\n".join(lines) + "\n"
        counts[name] = len(rows)

    table = io.StringIO(newline="")
    writer = csv.writer(table, lineterminator="\n")
    writer.writerow(["board_id", "ip_address", "detector_name"])
    for board, info in boards.items():
        writer.writerow([board, info["ip_address"], info["detector_name"]])
    outputs["board-ids.csv"] = table.getvalue()
    outputs["mapper.trip2026.conf"] = (
        "# Paths are relative to the Artemis repository working directory.\n"
        "# TSamidareMappingProcessor format; final column is number of data types.\n"
        + "".join(f"conf/map/samidare/{name}.map 1\n" for name, _, _ in DETECTORS)
    )
    destination.mkdir(parents=True, exist_ok=True)
    for name, content in outputs.items():
        (destination / name).write_text(content, encoding="utf-8")
    for name, count in counts.items():
        print(f"{name}.map: {count} channels")
    print(f"Total: {sum(counts.values())} channels, {len(boards)} boards")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Directory containing board-ip.csv and *-tmpl.csv")
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--beam-down-board", default="2F2C65023C", help="Confirmed replacement for YYYYYYYYYY")
    args = parser.parse_args()
    generate(args.source, args.output, args.beam_down_board)

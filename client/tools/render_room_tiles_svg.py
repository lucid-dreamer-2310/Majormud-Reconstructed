"""Render a Wayfarer RoomTileMap JSON export as a standalone SVG preview."""

from __future__ import annotations

import argparse
import html
import json
import textwrap
from pathlib import Path


COLOURS = {
    "street": "#374d5b",
    "trail": "#4d5340",
    "interior": "#594237",
    "forest": "#2a4f3a",
    "waterfront": "#1e5065",
    "cave": "#4c4b47",
    "dungeon": "#40444f",
    "crypt": "#524157",
    "sewer": "#454d36",
    "desert": "#765b36",
    "mountain": "#585e66",
    "arena": "#6e4b36",
}


def render(source: Path, destination: Path) -> None:
    layout = json.loads(source.read_text(encoding="utf-8"))
    tiles = layout["Tiles"]
    if not tiles or len(tiles) > 1000:
        raise ValueError("Expected 1–1000 room tiles")
    placed = layout["Placed"]
    unplaced = layout["Unplaced"]
    by_id = {tile["RoomId"]: tile for tile in tiles}
    min_x = min(tile["X"] for tile in tiles)
    max_x = max(tile["X"] for tile in tiles)
    min_y = min(tile["Y"] for tile in tiles)
    max_y = max(tile["Y"] for tile in tiles)
    cell_w, cell_h = 170, 116
    left, top = 44, 120
    width = max(760, left * 2 + (max_x - min_x + 1) * cell_w)
    bottom = top + (max_y - min_y + 1) * cell_h
    height = bottom + 92 + min(5, len(unplaced)) * 22

    def point(tile: dict) -> tuple[int, int]:
        return (
            left + (tile["X"] - min_x) * cell_w + cell_w // 2,
            top + (tile["Y"] - min_y) * cell_h + cell_h // 2,
        )

    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" role="img" aria-label="MajorMUD room tile map">',
        f'<rect width="{width}" height="{height}" fill="#0e171c"/>',
        f'<rect width="{width}" height="88" fill="#182a33"/>',
        '<text x="44" y="43" fill="#dfc590" font-family="Segoe UI, sans-serif" font-size="25" font-weight="700">MAJORMUD · ROOM TILES</text>',
        f'<text x="44" y="70" fill="#9fb5b8" font-family="Segoe UI, sans-serif" font-size="14">{len(tiles)} rooms · {len(placed)} placed links · {len(unplaced)} unplaced · center {html.escape(layout["Center"])}</text>',
    ]
    for edge in placed:
        source_tile = by_id.get(edge["Source"])
        target_tile = by_id.get(edge["Target"])
        if not source_tile or not target_tile:
            continue
        x1, y1 = point(source_tile)
        x2, y2 = point(target_tile)
        color = "#8fab9b" if edge["Enabled"] else "#b78b56"
        lines.append(
            f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{color}" stroke-width="7" stroke-linecap="round"/>'
        )
    for tile in tiles:
        x, y = point(tile)
        x -= cell_w // 2 - 5
        y -= cell_h // 2 - 5
        terrain = tile["Appearance"]["Terrain"]
        fill = COLOURS.get(terrain.lower(), "#28353e")
        center = tile["RoomId"] == layout["Center"]
        stroke = "#dfc590" if center else "#738d91"
        lines.append(
            f'<rect x="{x}" y="{y}" width="{cell_w - 10}" height="{cell_h - 10}" rx="8" fill="{fill}" stroke="{stroke}" stroke-width="{3 if center else 1}"/>'
        )
        lines.append(
            f'<text x="{x + 11}" y="{y + 22}" fill="#e4edf0" font-family="Consolas, monospace" font-size="12">{html.escape(tile["RoomId"])}</text>'
        )
        for index, title_line in enumerate(textwrap.wrap(tile["Name"], 21)[:2]):
            lines.append(
                f'<text x="{x + 11}" y="{y + 44 + index * 16}" fill="#f4f5ef" font-family="Segoe UI, sans-serif" font-size="12" font-weight="600">{html.escape(title_line)}</text>'
            )
        lines.append(
            f'<text x="{x + 11}" y="{y + 91}" fill="#c7d7cf" font-family="Segoe UI, sans-serif" font-size="11" letter-spacing="1">{html.escape(terrain.upper())}</text>'
        )
    lines.append(
        f'<text x="44" y="{bottom + 34}" fill="#dfc590" font-family="Segoe UI, sans-serif" font-size="15" font-weight="700">Unplaced connections</text>'
    )
    if not unplaced:
        lines.append(
            f'<text x="44" y="{bottom + 58}" fill="#9fb5b8" font-family="Segoe UI, sans-serif" font-size="12">None in this view</text>'
        )
    for index, edge in enumerate(unplaced[:5]):
        description = f'{edge["Source"]} {edge["Direction"]} → {edge["Target"]}: {edge["Reason"]}'
        lines.append(
            f'<text x="44" y="{bottom + 58 + index * 22}" fill="#9fb5b8" font-family="Consolas, monospace" font-size="12">{html.escape(description)}</text>'
        )
    if len(unplaced) > 5:
        lines.append(
            f'<text x="44" y="{bottom + 58 + 5 * 22}" fill="#9fb5b8" font-family="Segoe UI, sans-serif" font-size="12">…and {len(unplaced) - 5} more in JSON</text>'
        )
    lines.append("</svg>")
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("layout", type=Path)
    parser.add_argument("output", type=Path)
    options = parser.parse_args()
    render(options.layout, options.output)

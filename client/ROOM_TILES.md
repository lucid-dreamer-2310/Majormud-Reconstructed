# Room tiles and appearance metadata

Wayfarer treats each MajorMUD room as one tile in an overhead map. The
existing per-server SQLite atlas supplies room IDs, titles, descriptions,
and directional exits from converted V1.11p DAT records. The Room map tab
generates a local view around the current room or a selected tile; no map
image is required for each of the 26,720 source rooms.

## Placement

- The center room is `(0, 0)`. North, south, east, west, and diagonals each
  contribute one grid step. The view currently expands up to four steps.
- A connection supplies geometric evidence only when its reverse compass
  exit leads back to the source, both rooms exist, and both are on the same
  original map. Open/closed state does not change the tile layout.
- Vertical, cross-map, one-way, missing-target, and contradictory connections
  are listed as **unplaced connections**. A grid collision never overwrites
  an already placed room. The list is a review queue for future manual map
  annotations or portal links.
- The map is a client visualization. Source room and exit records remain the
  authority for movement and game behavior.

## Appearance

An unedited tile gets a conservative terrain suggestion from its title;
`unknown` is valid. This suggestion is labeled as such and does not imply a
native terrain rule. The editor stores manually chosen `terrain`, `floor`,
`walls`, `feature`, and `notes` in `room_appearances` inside that server's
atlas database. The imported source tables are replaced on **Import world
data**, while `room_appearances` is retained. **Use suggested appearance**
removes a manual row and returns to the title suggestion.

These fields are the foundation for later tile art or detailed room scenes.
There is no claim yet that a room title identifies every surface, light
source, obstacle, or special feature. Those should be authored from the DAT
description and live observations as needed.

The import also records three read-only source fields for each room: the
original ANSI map filename, numeric room type, and numeric light value.
They appear in the appearance editor as references, without assigning
unverified visual meaning to their numbers. Stock rooms overwhelmingly
refer to `WCCMAP01.ANS`, so that filename alone cannot locate a room on a
pixel map. Existing atlases can populate these fields with **Import world
data**; manually edited appearances survive that import.

The [Newhaven sample layout](examples/newhaven-room-tiles.json) generated
from the converted stock records places 13 rooms around the village entrance.
Its downward link from the narrow road to the arena is listed as unplaced.
An isolated atlas import also retained a manually entered cobblestone floor
after the source records were imported again.

Use **Export tiles** in the Room map tab to save the current view as JSON.
For a standalone image that GitHub can display, render that JSON with:

```powershell
python client/tools/render_room_tiles_svg.py room-tiles-1-2140.json room-tiles-1-2140.svg
```

The [Newhaven SVG preview](examples/newhaven-room-tiles.svg) was rendered
from the saved stock JSON with this tool.

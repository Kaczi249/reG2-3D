// The 3D view's debug side, for whoever is fixing it and not for the player.
//
// Two things come out of here: a panel over the frame (REG2_3D_DEBUGMENU=1, or the toggle key) and a telemetry line
// per frame in a JSONL file (REG2_3D_TELEMETRY=<file>), plus a dump of the cells that block the player without any
// geometry (REG2_3D_DUMPHOLES=<file.csv>). The panel is dense on purpose: the numbers the culling, the tiles and the
// models are tuned against, on one screen, so a change can be judged in a run instead of a dozen screenshots.
#pragma once

namespace PortDebug3D
{
// Reads the switches (they may change between runs and mid-run), resets the frame's counters. Call once per frame,
// before the panel and the telemetry line.
void BeginFrame();

// The coordinates frame of the 3D view (position, cell, heading, pitch), drawn on its own so it is there on every
// screenshot; REG2_3D_COORDS=0 turns it off.
void DrawCoords();

// The panel, in the HUD's own 640x480 layout. Drawn after the HUD, so it is never covered.
void DrawOverlay();

// The frame's numbers as one JSON object (no trailing comma, no newline).
const char* Json();

// Appends the frame's line to REG2_3D_TELEMETRY, when that names a file and the interval is due.
void WriteTelemetry();

// Writes the solid cells with no geometry to REG2_3D_DUMPHOLES as "level,x,y", once per bake.
void WriteHoleCells();
} // namespace PortDebug3D

// The frontend's page over a widescreen frame (docs-3d/README-3D.md, turn 517): the background art stretched across the
// whole frame (GLRenderer::SetDesignSize with SetDesignPage false), the page's own logo in its own pixels over the
// stretched art (masked to the badge, so the stretched copy of it is gone and no black box sits on the photo), and
// the page's own drawings (text, figures) in the 640x480 design's pixels centred in the frame.
#pragma once

namespace PortFrontend
{
// In Frontend::Render, right before DrawBackground: a screen whose art is the whole page (the score tables, the results,
// the credits, the loading art) keeps the 640x480 page — the art and the text drawn over it share the same centred
// pixels, with black bars where a wide frame reaches past it. The split pages (a photo beside the menu panel) keep the
// art stretched across the frame.
void BeforeBackground();
// In Frontend::Render, right after DrawBackground: the page's own logo in its own pixels over the art stretched across
// the frame (black where the settings menu covers the logo pad), then the page's drawings in the design's own pixels.
void Page();
// reG2-3D (turn 1011): MENU STYLE NEW (menu_shell.hpp): the screen's art is not drawn (the settings menu's page, whose
// whole page is the shell).
bool SkipsBackground();
// reG2-3D (turn 1011): MENU STYLE NEW: the bar behind the selected option of a page with a photo, in the design's
// coordinates; nothing in the classic style.
void Highlight(float left, float top, float right, float bottom);
} // namespace PortFrontend

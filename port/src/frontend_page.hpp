// The frontend's page over a widescreen frame (docs-3d/README-3D.md, turn 517): the background art stretched across the
// whole frame (GLRenderer::SetDesignSize with SetDesignPage false), the page's own logo in its own pixels over the
// stretched art (masked to the badge, so the stretched copy of it is gone and no black box sits on the photo), and
// the page's own drawings (text, figures) in the 640x480 design's pixels centred in the frame.
#pragma once

namespace PortFrontend
{
// In Frontend::Render, right after DrawBackground: the logo at its own shape over the art stretched across the frame
// (black where the settings menu covers the logo pad), then the page's drawings in the design's own pixels.
void Page();
} // namespace PortFrontend

// reG2-3D: a level's opening, played as the original plays it.
//
// The game puts passers-by, traffic and the car a gang member sends for just off the screen, and every one of them draws
// from the one random stream. The original's screen is always the same 4:3, so a level's first seconds go the same way
// each time, and the scripts' openings are staged on that. The port's box is another one with every shape of the
// screen, the 3D view, CAMERA ZOOM and the mouse's aim, and the opening of the Residential District (ste.scr) lost its
// end: the Zaibatsu Z-Type that runs the Redneck over and hits the parked car. So while the opening lasts the game's
// steps see the original's box; what is drawn between them keeps the port's.
// Defined in port/patches/Camera.cpp.patch.
#pragma once

namespace PortOpening
{
// In the first six seconds of a level; never in a network game, whose ends agree on their own box.
bool Running();
// An OriginalBox is alive: Camera::UpdateBoundaries makes the original's box.
bool Boxed();

// While alive every player's camera has the original's box (nothing is done if `on` is false or in a network game).
class OriginalBox
{
  public:
    explicit OriginalBox(bool on);
    ~OriginalBox();

  private:
    OriginalBox(const OriginalBox&);
    void operator=(const OriginalBox&);
    bool mOn;
};
} // namespace PortOpening

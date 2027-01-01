// The 3D view's radar: rotation with the character's heading and the GPS route along the street network.
#include "radar3d.hpp"

#if defined(GTA2_PORT_SDL)

#include "frame3d.hpp"
#include "minimap_internal.hpp"

#include "Hud.hpp"
#include "RouteFinder.hpp"
#include "fix16.hpp"
#include <SDL3/SDL.h>

#include <math.h>
#include <string.h>
#include <vector>

namespace PortRadar3D
{
namespace
{
const float kPi = 3.14159265358979323846f;
const int kMaxJunctions = 545;
// How far the player or the target may move before the route is rebuilt, and how often it is refreshed anyway (cells,
// frames) so a road closed or opened by a script is followed.
const float kRouteMove = 0.5f;
const int kRouteRefreshFrames = 30;
// The route line: width and the dark border around it, HUD pixels.
const float kRouteWidth = 2.4f;
const float kRouteBorder = 1.4f;

struct Pt
{
    float mX, mY;
};

bool ValidJunction(const Junction& j)
{
    return (j.mMinX | j.mMinY | j.mMaxX | j.mMaxY) != 0 && j.mMaxX >= j.mMinX && j.mMaxY >= j.mMinY;
}

void JunctionCentre(const Junction& j, float* pX, float* pY)
{
    // Bounds are cell indices at both ends, each a cell wide.
    *pX = (j.mMinX + j.mMaxX + 1) * 0.5f;
    *pY = (j.mMinY + j.mMaxY + 1) * 0.5f;
}

// A point projected onto a road segment's centre line, with the segment's junction ends.
struct RoadHit
{
    bool mOk = false;
    float mX = 0.0f, mY = 0.0f;
    int mJunction[2] = {0, 0};
    int mSegment = -1; // horizontal: index, vertical: 1024 + index
    float mDistSq = 1e30f;
};

void ConsiderSegment(const RouteFinder& rf, const JunctionSegment& seg, bool horizontal, int index, float x, float y,
                     RoadHit* pHit)
{
    const int j1 = seg.mJunctionNum1, j2 = seg.mJunctionNum2;
    if (!j1 || !j2 || j1 >= kMaxJunctions || j2 >= kMaxJunctions)
    {
        return;
    }
    if (!ValidJunction(rf.mJunctions[j1]) || !ValidJunction(rf.mJunctions[j2]) || seg.mMaxX < seg.mMinX ||
        seg.mMaxY < seg.mMinY)
    {
        return;
    }
    float px, py;
    if (horizontal)
    {
        px = fminf(fmaxf(x, static_cast<float>(seg.mMinX)), seg.mMaxX + 1.0f);
        py = (seg.mMinY + seg.mMaxY + 1) * 0.5f;
    }
    else
    {
        px = (seg.mMinX + seg.mMaxX + 1) * 0.5f;
        py = fminf(fmaxf(y, static_cast<float>(seg.mMinY)), seg.mMaxY + 1.0f);
    }
    const float dx = x - px, dy = y - py;
    const float d = dx * dx + dy * dy;
    if (d < pHit->mDistSq)
    {
        pHit->mOk = true;
        pHit->mX = px;
        pHit->mY = py;
        pHit->mJunction[0] = j1;
        pHit->mJunction[1] = j2;
        pHit->mSegment = horizontal ? index : 1024 + index;
        pHit->mDistSq = d;
    }
}

// A street to a neighbouring junction, by its length in blocks.
struct Street
{
    int mTo;
    float mLength;
};
typedef std::vector<std::vector<Street>> Streets; // by junction

// Every street both ways, so there is a way between any two places that streets connect. Against the traffic it counts
// longer: a block back up a one-way street rather than a long way round.
Streets StreetsOf(const RouteFinder& rf)
{
    const float kWrongWay = 3.0f;
    Streets streets(kMaxJunctions);
    for (int u = 1; u < kMaxJunctions; u++)
    {
        const Junction& ju = rf.mJunctions[u];
        const Link* links[4] = {&ju.mN, &ju.mS, &ju.mE, &ju.mW};
        for (const Link* pLink : links)
        {
            const int v = pLink->GetIndex_0040CE90();
            if (!v || !pLink->IsEnabled() || !ValidJunction(ju) || !ValidJunction(rf.mJunctions[v]))
            {
                continue;
            }
            float ux, uy, vx, vy;
            JunctionCentre(ju, &ux, &uy);
            JunctionCentre(rf.mJunctions[v], &vx, &vy);
            const float length = sqrtf((vx - ux) * (vx - ux) + (vy - uy) * (vy - uy));
            streets[u].push_back(Street{v, length});
            streets[v].push_back(Street{u, length * kWrongWay});
        }
    }
    return streets;
}

// The component of the RGEN road graph each junction is in, so a start and an end on different islands never make the
// search fail across a dead component.
int JunctionComponents(const RouteFinder& rf, const Streets& streets, int* pComp)
{
    for (int i = 0; i < kMaxJunctions; i++)
    {
        pComp[i] = 0;
    }
    int count = 0;
    std::vector<int> stack;
    for (int start = 1; start < kMaxJunctions; start++)
    {
        if (pComp[start] || !ValidJunction(rf.mJunctions[start]))
        {
            continue;
        }
        count++;
        pComp[start] = count;
        stack.clear();
        stack.push_back(start);
        while (!stack.empty())
        {
            const int u = stack.back();
            stack.pop_back();
            for (const Street& street : streets[u])
            {
                if (!pComp[street.mTo])
                {
                    pComp[street.mTo] = count;
                    stack.push_back(street.mTo);
                }
            }
        }
    }
    return count;
}

// Dijkstra over the junction graph inside component comp, from the two ends of the start segment to the two ends of
// the end segment; pOut gets the route from the start road point through the junction centres to the end road point
// and the destination.
bool RouteInComponent(const RouteFinder& rf, const Streets& streets, const RoadHit& start, const RoadHit& end,
                      float playerX, float playerY, float targetX, float targetY, int comp, const int* pComp,
                      std::vector<Pt>* pOut)
{
    float dist[kMaxJunctions];
    int prev[kMaxJunctions];
    bool used[kMaxJunctions];
    for (int i = 0; i < kMaxJunctions; i++)
    {
        dist[i] = 1e30f;
        prev[i] = -2;
        used[i] = false;
    }
    for (int k = 0; k < 2; k++)
    {
        const int j = start.mJunction[k];
        if (j <= 0 || j >= kMaxJunctions || !ValidJunction(rf.mJunctions[j]) || pComp[j] != comp)
        {
            continue;
        }
        float cx, cy;
        JunctionCentre(rf.mJunctions[j], &cx, &cy);
        const float d = sqrtf((cx - start.mX) * (cx - start.mX) + (cy - start.mY) * (cy - start.mY));
        if (d < dist[j])
        {
            dist[j] = d;
            prev[j] = -1;
        }
    }
    for (int iter = 0; iter < kMaxJunctions; iter++)
    {
        int u = -1;
        float best = 1e30f;
        for (int i = 1; i < kMaxJunctions; i++)
        {
            if (!used[i] && pComp[i] == comp && dist[i] < best)
            {
                best = dist[i];
                u = i;
            }
        }
        if (u < 0)
        {
            break;
        }
        used[u] = true;
        for (const Street& street : streets[u])
        {
            if (dist[u] + street.mLength < dist[street.mTo])
            {
                dist[street.mTo] = dist[u] + street.mLength;
                prev[street.mTo] = u;
            }
        }
    }
    int endNode = -1;
    float endCost = 1e30f;
    for (int k = 0; k < 2; k++)
    {
        const int j = end.mJunction[k];
        if (j <= 0 || j >= kMaxJunctions || !ValidJunction(rf.mJunctions[j]) || pComp[j] != comp || dist[j] >= 1e29f)
        {
            continue;
        }
        float cx, cy;
        JunctionCentre(rf.mJunctions[j], &cx, &cy);
        const float tail = sqrtf((end.mX - cx) * (end.mX - cx) + (end.mY - cy) * (end.mY - cy));
        if (dist[j] + tail < endCost)
        {
            endCost = dist[j] + tail;
            endNode = j;
        }
    }
    if (endNode < 0)
    {
        return false;
    }
    std::vector<int> path;
    for (int cur = endNode, guard = 0; cur > 0 && guard < kMaxJunctions; guard++)
    {
        path.push_back(cur);
        if (prev[cur] == -1)
        {
            break;
        }
        if (prev[cur] < -1)
        {
            path.clear();
            break;
        }
        cur = prev[cur];
    }
    if (path.empty())
    {
        return false;
    }
    pOut->clear();
    const auto add = [&](float x, float y) {
        if (!pOut->empty())
        {
            const Pt& last = pOut->back();
            if (fabsf(last.mX - x) < 0.05f && fabsf(last.mY - y) < 0.05f)
            {
                return;
            }
        }
        pOut->push_back(Pt{x, y});
    };
    add(playerX, playerY);
    add(start.mX, start.mY);
    for (size_t i = path.size(); i-- > 0;)
    {
        float cx, cy;
        JunctionCentre(rf.mJunctions[path[i]], &cx, &cy);
        add(cx, cy);
    }
    add(end.mX, end.mY);
    add(targetX, targetY);
    return pOut->size() >= 2;
}

bool BuildRoute(float playerX, float playerY, float targetX, float targetY, std::vector<Pt>* pOut)
{
    pOut->clear();
    if (!gRouteFinder)
    {
        return false;
    }
    const RouteFinder& rf = *gRouteFinder;
    const Streets streets = StreetsOf(rf);
    int comp[kMaxJunctions];
    const int compCount = JunctionComponents(rf, streets, comp);
    if (compCount <= 0)
    {
        return false;
    }
    const int hCount = rf.mHorzSegmentCount < kMaxJunctions ? rf.mHorzSegmentCount : kMaxJunctions;
    const int vCount = rf.mVertSegmentCount < kMaxJunctions ? rf.mVertSegmentCount : kMaxJunctions;
    // The nearest road segment to the player and to the target, per component.
    std::vector<RoadHit> startHit(compCount + 1), endHit(compCount + 1);
    for (int i = 0; i < hCount; i++)
    {
        const int j1 = rf.mHorzSegments[i].mJunctionNum1;
        if (j1 <= 0 || j1 >= kMaxJunctions || comp[j1] <= 0)
        {
            continue;
        }
        const int c = comp[j1];
        ConsiderSegment(rf, rf.mHorzSegments[i], true, i, playerX, playerY, &startHit[c]);
        ConsiderSegment(rf, rf.mHorzSegments[i], true, i, targetX, targetY, &endHit[c]);
    }
    for (int i = 0; i < vCount; i++)
    {
        const int j1 = rf.mVertSegments[i].mJunctionNum1;
        if (j1 <= 0 || j1 >= kMaxJunctions || comp[j1] <= 0)
        {
            continue;
        }
        const int c = comp[j1];
        ConsiderSegment(rf, rf.mVertSegments[i], false, i, playerX, playerY, &startHit[c]);
        ConsiderSegment(rf, rf.mVertSegments[i], false, i, targetX, targetY, &endHit[c]);
    }
    struct Candidate
    {
        int mComp;
        float mScore;
    };
    std::vector<Candidate> candidates;
    for (int c = 1; c <= compCount; c++)
    {
        if (startHit[c].mOk && endHit[c].mOk)
        {
            candidates.push_back(Candidate{c, sqrtf(startHit[c].mDistSq) + sqrtf(endHit[c].mDistSq)});
        }
    }
    for (size_t i = 1; i < candidates.size(); i++)
    {
        for (size_t k = i; k > 0 && candidates[k].mScore < candidates[k - 1].mScore; k--)
        {
            const Candidate tmp = candidates[k];
            candidates[k] = candidates[k - 1];
            candidates[k - 1] = tmp;
        }
    }
    for (const Candidate& cand : candidates)
    {
        const RoadHit& s = startHit[cand.mComp];
        const RoadHit& e = endHit[cand.mComp];
        if (s.mSegment == e.mSegment)
        {
            // Both on the same straight road segment: the route just runs along its centre line.
            pOut->clear();
            const auto add = [&](float x, float y) {
                if (pOut->empty() || fabsf(pOut->back().mX - x) > 0.05f || fabsf(pOut->back().mY - y) > 0.05f)
                {
                    pOut->push_back(Pt{x, y});
                }
            };
            add(playerX, playerY);
            add(s.mX, s.mY);
            add(e.mX, e.mY);
            add(targetX, targetY);
            return pOut->size() >= 2;
        }
        if (RouteInComponent(rf, streets, s, e, playerX, playerY, targetX, targetY, cand.mComp, comp, pOut))
        {
            return true;
        }
    }
    return false;
}

struct Destinations
{
    bool mMission = false;
    float mMissionX = 0.0f, mMissionY = 0.0f;
    bool mWaypoint = false;
    float mWaypointX = 0.0f, mWaypointY = 0.0f;
};

// The mission arrows (no gang info) and the player's MAP waypoint are separate routes: the mission objective in
// purple and the waypoint in blue, both shown at once when both exist.
Destinations FindDestinations(const PortMinimap::View& v)
{
    Destinations out;
    float best = 1e30f;
    if (gHud_2B00)
    {
        for (const Hud_Arrow& arrow : gHud_2B00->mArrows.mArray)
        {
            // Gang phones and the other gang arrows are not the mission's objective.
            if (arrow.mTargets.mGangInfo.mGang)
            {
                continue;
            }
            const ArrowTrace* pTrace = &arrow.mTargets.mPrimaryTarget;
            if (pTrace->HasNoTarget())
            {
                pTrace = &arrow.mTargets.mSecondaryTarget;
            }
            if (pTrace->HasNoTarget() || pTrace->mTargetType == ArrowTargetType::InfoPhone_5 ||
                pTrace->mTargetType == ArrowTargetType::Player_6)
            {
                continue;
            }
            const float tx = pTrace->mAimX.ToFloat(), ty = pTrace->mAimY.ToFloat();
            if (!(tx == tx) || !(ty == ty)) // an unset or NaN aim
            {
                continue;
            }
            const float dx = tx - v.mPlayerX, dy = ty - v.mPlayerY;
            const float d = dx * dx + dy * dy;
            if (!out.mMission || d < best)
            {
                out.mMission = true;
                best = d;
                out.mMissionX = tx;
                out.mMissionY = ty;
            }
        }
    }
    if (PortMinimap::sWaypoint)
    {
        out.mWaypoint = true;
        out.mWaypointX = PortMinimap::sWaypointX;
        out.mWaypointY = PortMinimap::sWaypointY;
    }
    return out;
}

struct RouteCache
{
    bool mHaveTarget = false;
    float mPlayerX = 0.0f, mPlayerY = 0.0f, mTargetX = 0.0f, mTargetY = 0.0f;
    u32 mMapVersion = 0;
    int mFrames = 0;
    std::vector<Pt> mPoints;
};
enum RouteKind
{
    kWaypointRoute,
    kMissionRoute,
    kNumRoutes
};
RouteCache sCaches[kNumRoutes];

// The flat screen offset of a world point on the minimap (before the monitor's lens), rotated with the view.
void FlatScreen(const PortMinimap::View& v, float wx, float wy, float* pDx, float* pDy)
{
    const float dx = (wx - v.mPlayerX) * v.mPixelsPerBlock;
    const float dy = (wy - v.mPlayerY) * v.mPixelsPerBlock;
    const float c = cosf(v.mRotation), s = sinf(v.mRotation);
    *pDx = c * dx - s * dy;
    *pDy = s * dx + c * dy;
}

// Clips the segment (x0, y0)-(x1, y1), offsets from the radar's centre, to the radar's shape; false if nothing is
// left.
bool ClipToRadar(const PortMinimap::View& v, float* pX0, float* pY0, float* pX1, float* pY1)
{
    float x0 = *pX0, y0 = *pY0, x1 = *pX1, y1 = *pY1;
    if (v.mRound)
    {
        const float r = (v.mHole[2] - v.mHole[0]) * 0.5f - 1.2f * v.mUi;
        const float dx = x1 - x0, dy = y1 - y0;
        const float a = dx * dx + dy * dy;
        const float b = 2.0f * (x0 * dx + y0 * dy);
        const float c = x0 * x0 + y0 * y0 - r * r;
        if (a < 1e-6f)
        {
            return c <= 0.0f;
        }
        const float disc = b * b - 4.0f * a * c;
        if (disc < 0.0f)
        {
            return false;
        }
        const float root = sqrtf(disc);
        float t0 = (-b - root) / (2.0f * a), t1 = (-b + root) / (2.0f * a);
        if (t1 < 0.0f || t0 > 1.0f)
        {
            return false;
        }
        t0 = t0 < 0.0f ? 0.0f : t0;
        t1 = t1 > 1.0f ? 1.0f : t1;
        if (t1 <= t0)
        {
            return false;
        }
        *pX0 = x0 + dx * t0, *pY0 = y0 + dy * t0;
        *pX1 = x0 + dx * t1, *pY1 = y0 + dy * t1;
        return true;
    }
    const float left = v.mHole[0] - v.mCentreX + 1.0f * v.mUi, right = v.mHole[2] - v.mCentreX - 1.0f * v.mUi;
    const float top = v.mHole[1] - v.mCentreY + 1.0f * v.mUi, bottom = v.mHole[3] - v.mCentreY - 1.0f * v.mUi;
    const float dx = x1 - x0, dy = y1 - y0;
    float t0 = 0.0f, t1 = 1.0f;
    const auto clip = [&](float p, float q) {
        if (fabsf(p) < 1e-6f)
        {
            return q >= 0.0f;
        }
        const float t = q / p;
        if (p < 0.0f)
        {
            if (t > t1)
            {
                return false;
            }
            if (t > t0)
            {
                t0 = t;
            }
        }
        else
        {
            if (t < t0)
            {
                return false;
            }
            if (t < t1)
            {
                t1 = t;
            }
        }
        return true;
    };
    if (!clip(-dx, x0 - left) || !clip(dx, right - x0) || !clip(-dy, y0 - top) || !clip(dy, bottom - y0))
    {
        return false;
    }
    if (t1 <= t0)
    {
        return false;
    }
    *pX0 = x0 + dx * t0, *pY0 = y0 + dy * t0;
    *pX1 = x0 + dx * t1, *pY1 = y0 + dy * t1;
    return true;
}

// Adds a screen-space segment (offsets from the radar's centre after the lens) as a quad, widened at both ends so
// bends fill.
void AddSegment(std::vector<f32>* pXyuv, std::vector<u32>* pColours, float x0, float y0, float x1, float y1, float width,
                u32 colour)
{
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.01f)
    {
        return;
    }
    const float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
    const float ex = dx / len * width * 0.5f, ey = dy / len * width * 0.5f;
    const float ax = x0 - ex, ay = y0 - ey, bx = x1 + ex, by = y1 + ey;
    const float quad[6][2] = {{ax + nx, ay + ny}, {bx + nx, by + ny}, {bx - nx, by - ny},
                              {ax + nx, ay + ny}, {bx - nx, by - ny}, {ax - nx, ay - ny}};
    for (const auto& p : quad)
    {
        pXyuv->push_back(p[0]);
        pXyuv->push_back(p[1]);
        pXyuv->push_back(0.0f);
        pXyuv->push_back(0.0f);
        pColours->push_back(colour);
    }
}

void DrawPolyline(const PortMinimap::View& v, const std::vector<Pt>& points, const u32* pRouteColours)
{
    std::vector<f32> xyuv[2];
    std::vector<u32> colours[2];
    const u32 inner = pRouteColours[0];
    const u32 border = pRouteColours[1];
    for (size_t i = 0; i + 1 < points.size(); i++)
    {
        float x0, y0, x1, y1;
        FlatScreen(v, points[i].mX, points[i].mY, &x0, &y0);
        FlatScreen(v, points[i + 1].mX, points[i + 1].mY, &x1, &y1);
        if (!ClipToRadar(v, &x0, &y0, &x1, &y1))
        {
            continue;
        }
        // Subdivide the visible piece so the monitor's lens bends it with the map.
        const float len = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
        const int steps = len > 1.0f ? static_cast<int>(len / 6.0f) + 1 : 1;
        float px = x0, py = y0;
        PortMinimap::Lens(v, &px, &py);
        for (int s = 1; s <= steps; s++)
        {
            const float t = static_cast<float>(s) / static_cast<float>(steps);
            float qx = x0 + (x1 - x0) * t, qy = y0 + (y1 - y0) * t;
            PortMinimap::Lens(v, &qx, &qy);
            AddSegment(&xyuv[0], &colours[0], v.mCentreX + px, v.mCentreY + py, v.mCentreX + qx, v.mCentreY + qy,
                       kRouteWidth * v.mUi, inner);
            AddSegment(&xyuv[1], &colours[1], v.mCentreX + px, v.mCentreY + py, v.mCentreX + qx, v.mCentreY + qy,
                       (kRouteWidth + 2.0f * kRouteBorder) * v.mUi, border);
            px = qx;
            py = qy;
        }
    }
    // The dark border under the coloured line.
    for (int pass = 1; pass >= 0; pass--)
    {
        if (!colours[pass].empty())
        {
            port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv[pass].data(), colours[pass].data(),
                             static_cast<s32>(colours[pass].size()));
        }
    }
}

} // namespace

float RadarRotation()
{
    if (!PortFrame3D::TppActive())
    {
        return 0.0f;
    }
    float rot = PortFrame3D::CameraYaw() + kPi;
    while (rot > kPi)
    {
        rot -= 2.0f * kPi;
    }
    while (rot < -kPi)
    {
        rot += 2.0f * kPi;
    }
    return rot;
}

void Reset()
{
    for (int k = 0; k < kNumRoutes; k++)
    {
        sCaches[k] = RouteCache();
    }
}

// The way in `pCache` brought up to date; true when it was worked out anew.
bool UpdateRoute(float playerX, float playerY, RouteCache* pCache, bool hasTarget, float targetX, float targetY)
{
    if (!hasTarget)
    {
        pCache->mHaveTarget = false;
        pCache->mPoints.clear();
        return false;
    }
    const u32 mapVersion = PortMinimap::sPictures[PortMinimap::kMapSlot][0].mVersion;
    pCache->mFrames++;
    const bool rebuild = !pCache->mHaveTarget || pCache->mFrames >= kRouteRefreshFrames ||
                         mapVersion != pCache->mMapVersion || fabsf(playerX - pCache->mPlayerX) > kRouteMove ||
                         fabsf(playerY - pCache->mPlayerY) > kRouteMove ||
                         fabsf(targetX - pCache->mTargetX) > kRouteMove || fabsf(targetY - pCache->mTargetY) > kRouteMove;
    if (rebuild)
    {
        pCache->mHaveTarget = true;
        pCache->mPlayerX = playerX;
        pCache->mPlayerY = playerY;
        pCache->mTargetX = targetX;
        pCache->mTargetY = targetY;
        pCache->mMapVersion = mapVersion;
        pCache->mFrames = 0;
        if (!BuildRoute(playerX, playerY, targetX, targetY, &pCache->mPoints))
        {
            pCache->mPoints.clear();
        }
    }
    return rebuild;
}

void DrawCachedRoute(const PortMinimap::View& v, RouteCache* pCache, bool hasTarget, float targetX, float targetY,
                     const u32* pColours)
{
    UpdateRoute(v.mPlayerX, v.mPlayerY, pCache, hasTarget, targetX, targetY);
    if (pCache->mPoints.size() >= 2)
    {
        DrawPolyline(v, pCache->mPoints, pColours);
    }
}

void DrawRoute(const PortMinimap::View& v)
{
    if (v.mUi <= 0.0f || v.mPixelsPerBlock <= 0.0f || v.mHole[2] <= v.mHole[0] || v.mHole[3] <= v.mHole[1])
    {
        return;
    }
    const Destinations dest = FindDestinations(v);
    const u32 waypointColours[2] = {PortMinimap::Rgba(0.35f, 0.78f, 1.0f, 0.95f * v.mAlpha),
                                    PortMinimap::Rgba(0.0f, 0.04f, 0.10f, 0.8f * v.mAlpha)};
    const u32 missionColours[2] = {PortMinimap::Rgba(0.78f, 0.36f, 1.0f, 0.95f * v.mAlpha),
                                   PortMinimap::Rgba(0.10f, 0.0f, 0.16f, 0.8f * v.mAlpha)};
    DrawCachedRoute(v, &sCaches[kWaypointRoute], dest.mWaypoint, dest.mWaypointX, dest.mWaypointY, waypointColours);
    DrawCachedRoute(v, &sCaches[kMissionRoute], dest.mMission, dest.mMissionX, dest.mMissionY, missionColours);
}

void SetWaypoint(float x, float y)
{
    PortMinimap::ToggleWaypoint(x, y, 0.0f);
}

Nav Navigation(float x, float y)
{
    static unsigned char sPixels[kNavSize * kNavSize * 4];
    static u32 sVersion = 0, sMap = 0;
    static float sAt[2] = {-1000.0f, 0.0f};
    static std::vector<Pt> sDrawn;
    static Uint64 sWhen = 0;
    Nav out;
    const unsigned char* pGround = PortMinimap::GroundKinds();
    if (!pGround)
    {
        return out;
    }
    PortMinimap::View v;
    v.mPlayerX = x;
    v.mPlayerY = y;
    const Destinations dest = FindDestinations(v);
    const int kind = dest.mWaypoint ? kWaypointRoute : kMissionRoute;
    out.mHasTarget = dest.mWaypoint || dest.mMission;
    out.mTarget[0] = dest.mWaypoint ? dest.mWaypointX : dest.mMissionX;
    out.mTarget[1] = dest.mWaypoint ? dest.mWaypointY : dest.mMissionY;
    UpdateRoute(x, y, &sCaches[kind], out.mHasTarget, out.mTarget[0], out.mTarget[1]);
    const std::vector<Pt>& way = sCaches[kind].mPoints;
    const u32 map = PortMinimap::sPictures[PortMinimap::kMapSlot][0].mVersion;
    const Uint64 now = SDL_GetTicks();
    const bool other = way.size() != sDrawn.size() || (!way.empty() && memcmp(&way[0], &sDrawn[0], way.size() * sizeof(Pt)) != 0);
    // The picture reaches 32 cells from where it was made and the tube shows 25; the way is shortened four times a second.
    if (map != sMap || fabsf(x - sAt[0]) > 5.0f || fabsf(y - sAt[1]) > 5.0f || (other && now - sWhen > 250))
    {
        sMap = map;
        sWhen = now;
        sAt[0] = x;
        sAt[1] = y;
        sDrawn = way;
        const int left = static_cast<int>(floorf(x)) - kNavSize / 2, top = static_cast<int>(floorf(y)) - kNavSize / 2;
        for (int cy = top; cy < top + kNavSize; cy++)
        {
            for (int cx = left; cx < left + kNavSize; cx++)
            {
                unsigned char* p = &sPixels[((cy & (kNavSize - 1)) * kNavSize + (cx & (kNavSize - 1))) * 4];
                const bool on = cx >= 0 && cy >= 0 && cx < PortMinimap::kMapBlocks && cy < PortMinimap::kMapBlocks;
                const int ground = on ? pGround[cy * PortMinimap::kMapBlocks + cx] : 3;
                p[0] = ground == 1 ? 255 : 0;
                p[1] = ground == 2 ? 255 : 0;
                p[2] = ground == 3 ? 255 : 0;
                p[3] = 0;
            }
        }
        const auto within = [](float at, int from) {
            const int cell = static_cast<int>(floorf(at)) - from;
            return from + (cell < 0 ? 0 : (cell > kNavSize - 1 ? kNavSize - 1 : cell));
        };
        const float kWide = 1.5f; // the way fades out over this much, half of it is its edge
        for (size_t i = 0; i + 1 < way.size(); i++)
        {
            const Pt &a = way[i], &b = way[i + 1];
            const float dx = b.mX - a.mX, dy = b.mY - a.mY;
            const int x1 = within(fmaxf(a.mX, b.mX) + kWide, left), y1 = within(fmaxf(a.mY, b.mY) + kWide, top);
            for (int cy = within(fminf(a.mY, b.mY) - kWide, top); cy <= y1; cy++)
            {
                for (int cx = within(fminf(a.mX, b.mX) - kWide, left); cx <= x1; cx++)
                {
                    const float px = static_cast<float>(cx) + 0.5f - a.mX, py = static_cast<float>(cy) + 0.5f - a.mY;
                    float t = (px * dx + py * dy) / fmaxf(dx * dx + dy * dy, 1e-6f);
                    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                    const float ox = px - t * dx, oy = py - t * dy;
                    const float near1 = 255.0f * fmaxf(0.0f, 1.0f - sqrtf(ox * ox + oy * oy) / kWide);
                    unsigned char& shown = sPixels[((cy & (kNavSize - 1)) * kNavSize + (cx & (kNavSize - 1))) * 4 + 3];
                    shown = static_cast<unsigned char>(fmaxf(static_cast<float>(shown), near1));
                }
            }
        }
        sVersion++;
    }
    out.mPixels = sPixels;
    out.mVersion = sVersion;
    return out;
}
} // namespace PortRadar3D

#endif

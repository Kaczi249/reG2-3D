#include "cull3d.hpp"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace PortCull3D
{
namespace
{
View sView = {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, 1.0f, 1.0f, false};
unsigned sViewSerial;

// The occlusion grid: +inf (no occluder), else the smallest far depth of an occluder box whose silhouette covers
// the whole tile. kOccNear is the depth below which nothing is projected (a box with a corner that near to the eye
// may wrap around it).
const float kOccNear = 0.1f;
const float kOccNone = 1e30f;
// Screen-fraction slack: the occluder hull is shrunk by it and the occludee rect grown by it, so float rounding
// can only ever favour drawing.
const float kOccSlack = 1e-3f;
// A box dropped by the test must be at least this much behind the occluder (cells).
const float kOccDepthMargin = 0.05f;
float sOccDepth[kOccRows * kOccCols];
View sOccView;
bool sOccActive;
int sOccOccluders;

bool Project(const View& v, float x, float y, float z, float* pSx, float* pSy, float* pDepth)
{
    const float dx = x - v.mEye[0], dy = y - v.mEye[1], dz = z - v.mEye[2];
    const float d = dx * v.mFwd[0] + dy * v.mFwd[1] + dz * v.mFwd[2];
    if (d < kOccNear)
    {
        return false;
    }
    const float s = dx * v.mRight[0] + dy * v.mRight[1] + dz * v.mRight[2];
    const float u = dx * v.mUp[0] + dy * v.mUp[1] + dz * v.mUp[2];
    *pSx = 0.5f + 0.5f * s / (d * v.mTanX);
    *pSy = 0.5f - 0.5f * u / (d * v.mTanY);
    *pDepth = d;
    return true;
}

float Cross(const float* px, const float* py, int o, int a, int b)
{
    return (px[a] - px[o]) * (py[b] - py[o]) - (py[a] - py[o]) * (px[b] - px[o]);
}

// The convex hull of the projected corners (monotone chain), counter-clockwise. A convex box projects onto the
// convex hull of its corners, so a screen point inside the hull is a direction that hits the box.
int ConvexHull(const float* px, const float* py, int n, float* hx, float* hy)
{
    int order[8];
    for (int i = 0; i < n; i++)
    {
        order[i] = i;
    }
    for (int i = 1; i < n; i++)
    {
        const int key = order[i];
        int j = i - 1;
        while (j >= 0 && (px[order[j]] > px[key] ||
                          (px[order[j]] == px[key] && py[order[j]] > py[key])))
        {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }
    int idx[16];
    int k = 0;
    for (int ii = 0; ii < n; ii++)
    {
        const int i = order[ii];
        while (k >= 2 && Cross(px, py, idx[k - 2], idx[k - 1], i) <= 0.0f)
        {
            k--;
        }
        idx[k++] = i;
    }
    const int lower = k + 1;
    for (int ii = n - 2; ii >= 0; ii--)
    {
        const int i = order[ii];
        while (k >= lower && Cross(px, py, idx[k - 2], idx[k - 1], i) <= 0.0f)
        {
            k--;
        }
        idx[k++] = i;
    }
    const int count = k - 1;
    for (int i = 0; i < count; i++)
    {
        hx[i] = px[idx[i]];
        hy[i] = py[idx[i]];
    }
    return count;
}

// The hull's x range at height y: the min and max x of its boundary on that line. False when the line misses it.
bool SpanAt(const float* hx, const float* hy, int n, float y, float* pMin, float* pMax)
{
    float lo = kOccNone, hi = -kOccNone;
    bool any = false;
    for (int i = 0; i < n; i++)
    {
        const int j = (i + 1 == n) ? 0 : i + 1;
        const float y1 = hy[i], y2 = hy[j];
        if (y1 == y2)
        {
            continue;
        }
        const float ylo = y1 < y2 ? y1 : y2;
        const float yhi = y1 > y2 ? y1 : y2;
        if (y < ylo || y > yhi)
        {
            continue;
        }
        const float t = (y - y1) / (y2 - y1);
        const float x = hx[i] + t * (hx[j] - hx[i]);
        lo = any && lo < x ? lo : x;
        hi = any && hi > x ? hi : x;
        any = true;
    }
    if (!any)
    {
        return false;
    }
    *pMin = lo;
    *pMax = hi;
    return true;
}
} // namespace

View MakeView(const PortPass3D::Camera& camera)
{
    View v = {};
    v.mValid = camera.mValid;
    v.mEye[0] = camera.mEye.mX;
    v.mEye[1] = camera.mEye.mY;
    v.mEye[2] = camera.mEye.mZ;
    v.mRight[0] = camera.mRight.mX;
    v.mRight[1] = camera.mRight.mY;
    v.mRight[2] = camera.mRight.mZ;
    v.mUp[0] = camera.mUp.mX;
    v.mUp[1] = camera.mUp.mY;
    v.mUp[2] = camera.mUp.mZ;
    v.mFwd[0] = camera.mFwd.mX;
    v.mFwd[1] = camera.mFwd.mY;
    v.mFwd[2] = camera.mFwd.mZ;
    v.mTanY = camera.mTanHalfFov > 1e-4f ? camera.mTanHalfFov : 1e-4f;
    v.mTanX = camera.mAspect > 1e-4f ? v.mTanY * camera.mAspect : v.mTanY;
    return v;
}

bool SameView(const View& a, const View& b)
{
    if (a.mValid != b.mValid)
    {
        return false;
    }
    for (int i = 0; i < 3; i++)
    {
        if (a.mEye[i] != b.mEye[i] || a.mRight[i] != b.mRight[i] || a.mUp[i] != b.mUp[i] || a.mFwd[i] != b.mFwd[i])
        {
            return false;
        }
    }
    return a.mTanX == b.mTanX && a.mTanY == b.mTanY;
}

void SetView(const PortPass3D::Camera& camera)
{
    const View v = MakeView(camera);
    if (SameView(v, sView))
    {
        return;
    }
    sView = v;
    ++sViewSerial;
}

const View& CurrentView()
{
    return sView;
}

unsigned ViewSerial()
{
    return sViewSerial;
}

bool SphereInView(const View& v, const float centre[3], float radius)
{
    if (!v.mValid)
    {
        return true;
    }
    const float dx = centre[0] - v.mEye[0];
    const float dy = centre[1] - v.mEye[1];
    const float dz = centre[2] - v.mEye[2];
    const float forward = dx * v.mFwd[0] + dy * v.mFwd[1] + dz * v.mFwd[2];
    if (forward < -2.0f * radius)
    {
        // Whole sphere behind the plane the corner test rejects at (nearest corner < -radius).
        return false;
    }
    if (forward <= radius)
    {
        // Straddles the eye's own plane: keep it.
        return true;
    }
    const float side = dx * v.mRight[0] + dy * v.mRight[1] + dz * v.mRight[2];
    const float above = dx * v.mUp[0] + dy * v.mUp[1] + dz * v.mUp[2];
    const float slackX = radius * (1.0f + v.mTanX) + 0.05f;
    const float slackY = radius * (1.0f + v.mTanY) + 0.05f;
    if (side > forward * v.mTanX + slackX || side < -(forward * v.mTanX + slackX))
    {
        return false;
    }
    if (above > forward * v.mTanY + slackY || above < -(forward * v.mTanY + slackY))
    {
        return false;
    }
    return true;
}

bool BoxInView(const View& v, const float mn[3], const float mx[3], float radius)
{
    if (!v.mValid)
    {
        return true;
    }
    const float centre[3] = {(mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f};
    if (radius > 0.0f && !SphereInView(v, centre, radius))
    {
        return false;
    }
    // The box against the view, plane by plane: a box is dropped only when all eight corners are outside ONE of
    // the view's planes. A wall running along the edge of the screen, a floor the camera stands on, or a box that
    // contains the eye all keep their corners spread over several planes, so they stay; the centre alone would
    // throw those away, which is what left holes where walls should be.
    float nearest = -1e30f;
    float rightmost = -1e30f, leftmost = -1e30f, topmost = -1e30f, bottommost = -1e30f;
    for (int corner = 0; corner < 8; corner++)
    {
        const float px = (corner & 1) ? mx[0] : mn[0];
        const float py = (corner & 2) ? mx[1] : mn[1];
        const float pz = (corner & 4) ? mx[2] : mn[2];
        const float rx = px - v.mEye[0];
        const float ry = py - v.mEye[1];
        const float rz = pz - v.mEye[2];
        const float forward = rx * v.mFwd[0] + ry * v.mFwd[1] + rz * v.mFwd[2];
        const float side = rx * v.mRight[0] + ry * v.mRight[1] + rz * v.mRight[2];
        const float above = rx * v.mUp[0] + ry * v.mUp[1] + rz * v.mUp[2];
        nearest = forward > nearest ? forward : nearest;
        rightmost = forward * v.mTanX - side > rightmost ? forward * v.mTanX - side : rightmost;
        leftmost = forward * v.mTanX + side > leftmost ? forward * v.mTanX + side : leftmost;
        topmost = forward * v.mTanY - above > topmost ? forward * v.mTanY - above : topmost;
        bottommost = forward * v.mTanY + above > bottommost ? forward * v.mTanY + above : bottommost;
    }
    const float kMargin = 0.05f;
    if (nearest < -radius || rightmost < -kMargin || leftmost < -kMargin || topmost < -kMargin ||
        bottommost < -kMargin)
    {
        return false;
    }
    return true;
}

bool OcclusionEnabled()
{
    // Read every call (once per view): the API's `env` command can flip it while the game runs, so on/off pictures
    // can be taken from one process at one game time.
    // Off unless asked for (REG2_3D_OCCLUSION=1). Since the mass rule of turn 1000 (386 cells in 180 boxes) the grid
    // hides 0 to 91 of about 4 100 batches in a street view and 0 lights, and the draw count moves by -34 to +14,
    // against 0.01 ms of grid and 0.02 to 0.05 ms of box tests a frame: it costs more than it saves.
    const char* pSwitch = getenv("REG2_3D_OCCLUSION");
    return pSwitch && *pSwitch && atoi(pSwitch) != 0;
}

void OcclusionReset(const View& v)
{
    sOccView = v;
    sOccOccluders = 0;
    sOccActive = OcclusionEnabled() && v.mValid;
    if (sOccActive)
    {
        for (int i = 0; i < kOccRows * kOccCols; i++)
        {
            sOccDepth[i] = kOccNone;
        }
    }
}

void OcclusionAddOccluder(const float mn[3], const float mx[3])
{
    if (!sOccActive)
    {
        return;
    }
    // The drawn face of a block can sit a hair outside its cell (the bake lifts an edited face by 0.02), so the
    // occluder box is shrunk before it is projected: its hull can then only be smaller than the solid body.
    const float kOccShrink = 0.03f;
    float boxMin[3], boxMax[3];
    for (int a = 0; a < 3; a++)
    {
        boxMin[a] = mn[a] + kOccShrink;
        boxMax[a] = mx[a] - kOccShrink;
        if (boxMin[a] >= boxMax[a])
        {
            return;
        }
    }
    float px[8], py[8], pz[8];
    float yMin = kOccNone, yMax = -kOccNone, zMax = -kOccNone;
    for (int c = 0; c < 8; c++)
    {
        const float x = (c & 1) ? boxMax[0] : boxMin[0];
        const float y = (c & 2) ? boxMax[1] : boxMin[1];
        const float z = (c & 4) ? boxMax[2] : boxMin[2];
        if (!Project(sOccView, x, y, z, &px[c], &py[c], &pz[c]))
        {
            return; // touches the eye plane: not a safe occluder
        }
        yMin = py[c] < yMin ? py[c] : yMin;
        yMax = py[c] > yMax ? py[c] : yMax;
        zMax = pz[c] > zMax ? pz[c] : zMax;
    }
    float hx[8], hy[8];
    const int hn = ConvexHull(px, py, 8, hx, hy);
    if (hn < 3)
    {
        return;
    }
    ++sOccOccluders;
    const int rows = kOccRows;
    const int cols = kOccCols;
    int r0 = static_cast<int>(ceilf((yMin + kOccSlack) * static_cast<float>(rows)));
    int r1 = static_cast<int>(floorf((yMax - kOccSlack) * static_cast<float>(rows))) - 1;
    if (r0 < 0)
    {
        r0 = 0;
    }
    if (r1 > rows - 1)
    {
        r1 = rows - 1;
    }
    for (int r = r0; r <= r1; r++)
    {
        const float ya = static_cast<float>(r) / static_cast<float>(rows);
        const float yb = static_cast<float>(r + 1) / static_cast<float>(rows);
        float la = 0.0f, ra = 0.0f, lb = 0.0f, rb = 0.0f;
        if (!SpanAt(hx, hy, hn, ya, &la, &ra) || !SpanAt(hx, hy, hn, yb, &lb, &rb))
        {
            continue;
        }
        // The left boundary of a convex region is convex in y and the right one concave, so over the tile row's
        // band their worst values are at the band's own edges: a rectangle inside [lMax, rMin] x [ya, yb] lies
        // wholly inside the hull.
        const float lMax = la > lb ? la : lb;
        const float rMin = ra < rb ? ra : rb;
        int c0 = static_cast<int>(ceilf((lMax + kOccSlack) * static_cast<float>(cols)));
        int c1 = static_cast<int>(floorf((rMin - kOccSlack) * static_cast<float>(cols))) - 1;
        if (c0 < 0)
        {
            c0 = 0;
        }
        if (c1 > cols - 1)
        {
            c1 = cols - 1;
        }
        float* pRow = sOccDepth + r * cols;
        for (int c = c0; c <= c1; c++)
        {
            if (zMax < pRow[c])
            {
                pRow[c] = zMax;
            }
        }
    }
}

bool OcclusionActive()
{
    // An empty grid (a view with no solid mass in it) hides nothing: the test is off, not a scan of empty tiles.
    return sOccActive && sOccOccluders > 0;
}

bool BoxOccluded(const float mn[3], const float mx[3], float radius)
{
    if (!OcclusionActive())
    {
        return false;
    }
    // The cheap pre-test on the box's centre: every point of the box is at least radius nearer the eye than the
    // centre, so a tile at the centre that holds an occluder no nearer than that cannot hide the box — and a box
    // whose centre is on a visible tile (most of them) is answered in one projection instead of nine.
    if (radius > 0.0f)
    {
        const float centre[3] = {(mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f};
        float sx = 0.0f, sy = 0.0f, depth = 0.0f;
        if (!Project(sOccView, centre[0], centre[1], centre[2], &sx, &sy, &depth))
        {
            return false;
        }
        const int c = static_cast<int>(floorf(sx * static_cast<float>(kOccCols)));
        const int r = static_cast<int>(floorf(sy * static_cast<float>(kOccRows)));
        if (c < 0 || c >= kOccCols || r < 0 || r >= kOccRows)
        {
            return false; // the centre is off screen: the frustum test's business
        }
        if (sOccDepth[r * kOccCols + c] >= depth - radius - kOccDepthMargin)
        {
            return false;
        }
    }
    float xmin = kOccNone, xmax = -kOccNone, ymin = kOccNone, ymax = -kOccNone, zmin = kOccNone;
    for (int c = 0; c < 8; c++)
    {
        const float x = (c & 1) ? mx[0] : mn[0];
        const float y = (c & 2) ? mx[1] : mn[1];
        const float z = (c & 4) ? mx[2] : mn[2];
        float sx = 0.0f, sy = 0.0f, depth = 0.0f;
        if (!Project(sOccView, x, y, z, &sx, &sy, &depth))
        {
            return false; // a corner at or behind the eye: keep
        }
        xmin = sx < xmin ? sx : xmin;
        xmax = sx > xmax ? sx : xmax;
        ymin = sy < ymin ? sy : ymin;
        ymax = sy > ymax ? sy : ymax;
        zmin = depth < zmin ? depth : zmin;
    }
    const int rows = kOccRows;
    const int cols = kOccCols;
    int c0 = static_cast<int>(floorf((xmin - kOccSlack) * static_cast<float>(cols)));
    int c1 = static_cast<int>(floorf((xmax + kOccSlack) * static_cast<float>(cols)));
    int r0 = static_cast<int>(floorf((ymin - kOccSlack) * static_cast<float>(rows)));
    int r1 = static_cast<int>(floorf((ymax + kOccSlack) * static_cast<float>(rows)));
    if (c1 < 0 || c0 > cols - 1 || r1 < 0 || r0 > rows - 1)
    {
        return false; // off screen: the frustum test's business
    }
    if (c0 < 0)
    {
        c0 = 0;
    }
    if (c1 > cols - 1)
    {
        c1 = cols - 1;
    }
    if (r0 < 0)
    {
        r0 = 0;
    }
    if (r1 > rows - 1)
    {
        r1 = rows - 1;
    }
    const float limit = zmin - kOccDepthMargin;
    for (int r = r0; r <= r1; r++)
    {
        const float* pRow = sOccDepth + r * cols;
        for (int c = c0; c <= c1; c++)
        {
            if (pRow[c] >= limit)
            {
                return false;
            }
        }
    }
    return true;
}

bool SphereOccluded(const float centre[3], float radius)
{
    const float mn[3] = {centre[0] - radius, centre[1] - radius, centre[2] - radius};
    const float mx[3] = {centre[0] + radius, centre[1] + radius, centre[2] + radius};
    return BoxOccluded(mn, mx, radius);
}

int OccludersAdded()
{
    return sOccOccluders;
}
} // namespace PortCull3D

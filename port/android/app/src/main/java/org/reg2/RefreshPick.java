package org.reg2;

// reG2-3D: which of a screen's refresh rates suits the game's FRAME LIMIT. No Android classes in here, so that a desktop
// Java runs its test: tools/android/RefreshPickTest.java.
final class RefreshPick {
    // A rate this near to a whole multiple of the limit counts as one: 59.94 Hz is 60.
    private static final float TOLERANCE = 0.01f;
    // A slower screen would save little, and touch and the system's own animations would drag on it.
    private static final int SLOWEST = 60;

    private RefreshPick() {
    }

    // The index of the rate to ask for; -1 without rates. limit: frames a second, 0 for the screen's own rate.
    // The game shows each frame for a whole number of refreshes, so a limit is only met by a multiple of it: the lowest
    // one from 60 Hz up (a cooler phone), else the highest below. No multiple at all (90 or 144 Hz alone at 60), or no
    // limit: the fastest rate, whose whole refreshes come nearest to a limit.
    static int pick(float[] rates, int limit) {
        int fastest = -1;
        int fit = -1;
        for (int i = 0; i < rates.length; i++) {
            if (fastest < 0 || rates[i] > rates[fastest]) {
                fastest = i;
            }
            if (limit > 0 && isMultiple(rates[i], limit) && (fit < 0 || suitsBetter(rates[i], rates[fit]))) {
                fit = i;
            }
        }
        return fit >= 0 ? fit : fastest;
    }

    private static boolean isMultiple(float rate, int limit) {
        int times = Math.round(rate / limit);
        return times >= 1 && Math.abs(rate - times * limit) <= times * limit * TOLERANCE;
    }

    private static boolean suitsBetter(float rate, float than) {
        boolean slow = rate < SLOWEST * (1 - TOLERANCE);
        boolean thanSlow = than < SLOWEST * (1 - TOLERANCE);
        return slow != thanSlow ? thanSlow : slow ? rate > than : rate < than;
    }
}

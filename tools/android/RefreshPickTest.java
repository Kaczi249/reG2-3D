package org.reg2;

// The refresh rate a phone asks for at each FRAME LIMIT (RefreshPick.java), over the sets of rates real screens have.
// From the repository's root, any JDK, no Android SDK; prints each case and exits 1 when one fails:
//   javac -d build/refresh-test port/android/app/src/main/java/org/reg2/RefreshPick.java tools/android/RefreshPickTest.java
//   java -cp build/refresh-test org.reg2.RefreshPickTest
public class RefreshPickTest {
    private static int sFailed;

    private static void check(float[] rates, float at30, float at60, float atScreen) {
        int[] limits = {30, 60, 0};
        float[] wanted = {at30, at60, atScreen};
        for (int i = 0; i < limits.length; i++) {
            float got = rates[RefreshPick.pick(rates, limits[i])];
            boolean ok = got == wanted[i];
            sFailed += ok ? 0 : 1;
            System.out.println((ok ? "PASS " : "FAIL ") + java.util.Arrays.toString(rates) + " limit "
                    + (limits[i] == 0 ? "SCREEN" : limits[i]) + " -> " + got + (ok ? "" : ", wanted " + wanted[i]));
        }
    }

    public static void main(String[] args) {
        //                                        30       60       SCREEN
        check(new float[] {60},                   60,      60,      60);
        check(new float[] {60, 90},               60,      60,      90);
        check(new float[] {90, 60},               60,      60,      90); // the order says nothing
        check(new float[] {60, 90, 120},          60,      60,      120);
        check(new float[] {60, 120},              60,      60,      120);
        check(new float[] {60, 120, 144},         60,      60,      144);
        check(new float[] {59.94f},               59.94f,  59.94f,  59.94f);
        check(new float[] {59.94f, 89.91f},       59.94f,  59.94f,  89.91f);
        check(new float[] {60.000004f, 90.0f},    60.000004f, 60.000004f, 90); // as Android gives them
        // Nothing fits 60: the fastest. 90 is three refreshes a frame at 30.
        check(new float[] {90},                   90,      90,      90);
        check(new float[] {90, 120},              90,      120,     120);
        check(new float[] {144},                  144,     144,     144);
        check(new float[] {90, 144},              90,      144,     144);
        // Slower than 60 only where nothing else fits
        check(new float[] {24, 30, 48, 60, 120},  60,      60,      120);
        check(new float[] {30, 50},               30,      50,      50);
        boolean none = RefreshPick.pick(new float[0], 60) == -1;
        sFailed += none ? 0 : 1;
        System.out.println((none ? "PASS" : "FAIL") + " no rates -> -1");
        System.out.println(sFailed == 0 ? "all passed" : sFailed + " failed");
        System.exit(sFailed == 0 ? 0 : 1);
    }
}

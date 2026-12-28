package org.reg2;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.os.SystemClock;

// reG2-3D (docs-3d/UPSTREAM-3D.md): starts the game afresh when the system makes its activity again. The game cannot run
// twice in a process, and a process that ends itself in front may leave the player on the home screen: this activity, in
// a process of its own, waits for the old one to be gone and opens the game.
public class RestartActivity extends Activity {
    static final String EXTRA_PID = "org.reg2.pid";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        int pid = getIntent().getIntExtra(EXTRA_PID, 0);
        if (pid > 0) {
            Process.killProcess(pid); // only a process of this app can be: the system refuses any other
            for (int i = 0; i < 40 && new java.io.File("/proc/" + pid).exists(); i++) {
                SystemClock.sleep(25);
            }
        }
        startActivity(new Intent(this, GameActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        finish();
        Runtime.getRuntime().exit(0);
    }
}

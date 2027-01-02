namespace HolderLinux {

// The scripts that are running now, in any project, followed until they end.
public class ScriptRuns : Object {
    public class Running : Object {
        public string run_id { get; construct; }
        public string project_id { get; construct; }
        public string card_id { get; construct; }
        public string title { get; construct; }
        // The last line it printed.
        public string line { get; internal set; default = ""; }
        internal uint failures = 0;

        public Running(string run_id, string project_id, string card_id, string title) {
            Object(run_id: run_id, project_id: project_id, card_id: card_id, title: title);
        }
    }

    internal static uint look_again_ms = 500;
    private const uint MOST_FAILURES = 20;

    private IScriptsApi? api; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private uint waiting = 0;
    public Gee.ArrayList<Running> all { get; private set; default = new Gee.ArrayList<Running>(); }

    // One started, ended or said something.
    public signal void changed();
    public signal void ended(Running running, string status);

    public void set_api_client(IScriptsApi? backend) {
        if (api == backend) return;
        api = backend;
        all.clear();
        changed();
    }

    public Running? of_script(string card_id) {
        foreach (var running in all) if (running.card_id == card_id) return running;
        return null;
    }

    public void follow(Running started) {
        foreach (var running in all) if (running.run_id == started.run_id) return;
        all.add(started);
        changed();
        wait();
    }

    private void wait() {
        if (waiting != 0 || all.size == 0) return;
        waiting = Timeout.add(look_again_ms, () => {
            waiting = 0;
            look.begin();
            return Source.REMOVE;
        });
    }

    private async void look() {
        var now = new Gee.ArrayList<Running>();
        now.add_all(all);
        foreach (var running in now) {
            if (api == null) return;
            var asked = (!) api;
            try {
                var found = yield asked.get_script_run(running.run_id);
                if (asked != api) return;
                running.failures = 0;
                if (found.run.running) {
                    running.line = last_line(found.output);
                } else {
                    all.remove(running);
                    ended(running, found.run.status);
                }
            } catch (Error e) {
                if (asked != api) return;
                // The next answer may come.
                if (++running.failures >= MOST_FAILURES) {
                    all.remove(running);
                    ended(running, "lost");
                }
            }
        }
        changed();
        wait();
    }

    internal static string last_line(string output) {
        var lines = output.strip().split("\n");
        return lines.length > 0 ? lines[lines.length - 1].strip() : "";
    }
}

}

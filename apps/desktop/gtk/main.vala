#if HOLDER_WINDOWS
[CCode (has_target = true)]
private delegate void ShowFunc();
[CCode (cname = "holder_windows_ask_open_holder")]
private extern bool ask_open_holder(string application_id);
[CCode (cname = "holder_windows_listen")]
private extern void listen_for_new_holder([CCode (scope = "forever")] ShowFunc show);
[CCode (cname = "holder_windows_stop_listening")]
private extern void stop_listening_for_new_holder();
#endif

[CCode (cname = "holder_macos_limit_open_files")]
private extern void limit_open_files();

private bool parse_dimension(string value, string name, out int result) {
    result = 0;
    if (!int.try_parse(value, out result) || result <= 0) {
        stderr.printf("Invalid %s value: %s\n", name, value);
        return false;
    }
    return true;
}

public int main(string[] args) {
    limit_open_files();
    int width = 0;
    int height = 0;
    var forwarded = new Gee.ArrayList<string>();
    forwarded.add(args[0]);

    for (int i = 1; i < args.length; i++) {
        var arg = args[i];

        if (arg.has_prefix("--width=")) {
            if (!parse_dimension(arg.substring("--width=".length), "width", out width)) {
                return 1;
            }
            continue;
        }
        if (arg == "--width") {
            if (i + 1 >= args.length || !parse_dimension(args[++i], "width", out width)) {
                stderr.printf("Missing or invalid value for --width\n");
                return 1;
            }
            continue;
        }

        if (arg.has_prefix("--height=")) {
            if (!parse_dimension(arg.substring("--height=".length), "height", out height)) {
                return 1;
            }
            continue;
        }
        if (arg == "--height") {
            if (i + 1 >= args.length || !parse_dimension(args[++i], "height", out height)) {
                stderr.printf("Missing or invalid value for --height\n");
                return 1;
            }
            continue;
        }

        forwarded.add(arg);
    }

    // In a macOS app bundle GTK has to be told where its runtime is, before GTK starts.
    if (HolderLinux.PLATFORM == "darwin") {
        HolderLinux.BundleEnvironment.configure(HolderLinux.BackendEnsure.program_directory());
    }

#if HOLDER_WINDOWS
    // Holder needs no D-Bus on Windows, and GLib waits forever when it joins one that another program started
    // with a different home folder. With this address, it doesn't look for one.
    Environment.set_variable("DBUS_SESSION_BUS_ADDRESS", "disabled:", true);

    // With an option such as --help, there's nothing to ask the open Holder.
    if (forwarded.size == 1 && ask_open_holder(HolderLinux.App.resolve_application_id())) return 0;
#endif

    var app = new HolderLinux.App(width, height);
#if HOLDER_WINDOWS
    listen_for_new_holder(() => app.activate());
    // From here on, starting Holder opens a new one.
    app.closing.connect(() => stop_listening_for_new_holder());
    app.shutdown.connect(() => stop_listening_for_new_holder());
#endif
    int status = app.run(forwarded.to_array());
    return app.startup_failed ? 1 : status;
}

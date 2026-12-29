using GLib;

namespace HolderLinux.Tests {

private string make_temp_dir() {
    try {
        return DirUtils.make_tmp("holder-recovery-service-test-XXXXXX");
    } catch (FileError e) {
        assert_not_reached();
    }
}

private void test_build_safe_filename_replaces_spaces() {
    var service = new HolderLinux.RecoveryService();
    assert(service.build_safe_filename("Project Name") == "Project-Name-recovery.holder");
}

private void test_save_and_load_payload_round_trip() {
    var service = new HolderLinux.RecoveryService();
    var temp_dir = make_temp_dir();
    var path = Path.build_filename(temp_dir, "token.holder");

    try {
        service.save_payload_to_path(path, "{\"token\":\"abc\"}");
    } catch (Error e) {
        assert_not_reached();
    }

    string payload = "";
    try {
        payload = service.load_payload_from_path(path);
    } catch (Error e) {
        assert_not_reached();
    }

    assert(payload == "{\"token\":\"abc\"}");
}

private void test_save_payload_to_path_validates_inputs() {
    var service = new HolderLinux.RecoveryService();

    try {
        service.save_payload_to_path("   ", "payload");
        assert_not_reached();
    } catch (Error e) {
        assert(e.message.contains("Please choose a local filesystem path."));
    }

    try {
        service.save_payload_to_path("/tmp/out.holder", "   ");
        assert_not_reached();
    } catch (Error e) {
        assert(e.message.contains("Empty recovery token payload."));
    }
}

private void test_load_payload_from_path_validates_inputs() {
    var service = new HolderLinux.RecoveryService();

    try {
        service.load_payload_from_path("   ");
        assert_not_reached();
    } catch (Error e) {
        assert(e.message.contains("Please choose a local filesystem path."));
    }

    var temp_dir = make_temp_dir();
    var empty_path = Path.build_filename(temp_dir, "empty.holder");
    try {
        FileUtils.set_contents(empty_path, "   ");
    } catch (FileError e) {
        assert_not_reached();
    }

    try {
        service.load_payload_from_path(empty_path);
        assert_not_reached();
    } catch (Error e) {
        assert(e.message.contains("Selected file is empty."));
    }
}

private void test_save_payload_to_path_reports_file_error() {
    var service = new HolderLinux.RecoveryService();
    var temp_dir = make_temp_dir();
    var blocked_path = Path.build_filename(temp_dir, "blocked");
    assert(DirUtils.create(blocked_path, 0700) == 0);

    try {
        service.save_payload_to_path(blocked_path, "payload");
        assert_not_reached();
    } catch (Error e) {
        assert(e.message.length > 0);
    }
}

private void test_load_payload_from_path_reports_file_error() {
    var service = new HolderLinux.RecoveryService();
    var temp_dir = make_temp_dir();
    var dir_path = Path.build_filename(temp_dir, "blocked");
    assert(DirUtils.create(dir_path, 0700) == 0);

    try {
        service.load_payload_from_path(dir_path);
        assert_not_reached();
    } catch (Error e) {
        assert(e.message.length > 0);
        assert(!e.message.contains("Selected file is empty."));
    }
}

public static int main(string[] args) {
    Test.init(ref args);

    Test.add_func("/holder/recovery-service/build-safe-filename-replaces-spaces",
                  test_build_safe_filename_replaces_spaces);
    Test.add_func("/holder/recovery-service/save-and-load-payload-round-trip",
                  test_save_and_load_payload_round_trip);
    Test.add_func("/holder/recovery-service/save-payload-to-path-validates-inputs",
                  test_save_payload_to_path_validates_inputs);
    Test.add_func("/holder/recovery-service/load-payload-from-path-validates-inputs",
                  test_load_payload_from_path_validates_inputs);
    Test.add_func("/holder/recovery-service/save-payload-to-path-reports-file-error",
                  test_save_payload_to_path_reports_file_error);
    Test.add_func("/holder/recovery-service/load-payload-from-path-reports-file-error",
                  test_load_payload_from_path_reports_file_error);

    return Test.run();
}

}

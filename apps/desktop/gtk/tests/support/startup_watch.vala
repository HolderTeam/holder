namespace HolderLinuxTests {

// Names the startup step about to run, so a test that stalls before its first case can be explained.
[CCode (cname = "holder_test_startup_step")]
private extern static void startup_step(string step);

[CCode (cname = "holder_test_startup_done")]
private extern static void startup_done();

}

# Four sequential holderd invocations each enforce a 90-second deadline.
set(recovery_test "CLI startup can retry a failed database rebuild")
list(FIND holder_daemon_tests_TESTS "${recovery_test}" recovery_index)
if(NOT recovery_index EQUAL -1)
  set_tests_properties("${recovery_test}" PROPERTIES TIMEOUT 380)
endif()

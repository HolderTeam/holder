function(holder_set_daemon_test_timeout test_name seconds)
  list(FIND holder_daemon_tests_TESTS "${test_name}" test_index)
  if(NOT test_index EQUAL -1)
    set_tests_properties("${test_name}" PROPERTIES TIMEOUT "${seconds}")
  endif()
endfunction()

# Four sequential holderd invocations each enforce a 90-second deadline.
holder_set_daemon_test_timeout("CLI startup can retry a failed database rebuild" 380)

# Plain and encrypted projects each poll for up to 30 seconds, then check a second checkout.
holder_set_daemon_test_timeout(
  "Daemon discovers an existing PDF and Core can read its result from a second checkout" 90)

# Each section sets up two projects again. On GitHub's Windows computers that takes over 100 seconds.
holder_set_daemon_test_timeout(
  "A delegated assignment has one immutable scope and a finite lifetime" 360)
holder_set_daemon_test_timeout(
  "One reviewed plan binds new cards and existing destinations to a run" 360)

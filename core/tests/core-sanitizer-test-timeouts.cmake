# The 2,000-card restore can approach the sanitizer suite's default 30-second timeout.
set(restore_test "Restore writes a large snapshot as one commit")
list(FIND holder_core_tests_TESTS "${restore_test}" restore_test_index)
if(NOT restore_test_index EQUAL -1)
  set_tests_properties("${restore_test}" PROPERTIES TIMEOUT 60)
endif()

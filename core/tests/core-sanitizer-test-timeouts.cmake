# The 2,000-card restore can approach the sanitizer suite's default 30-second timeout.
set(restore_test "Restore writes a large snapshot as one commit")
list(FIND holder_core_tests_TESTS "${restore_test}" restore_test_index)
if(NOT restore_test_index EQUAL -1)
  set_tests_properties("${restore_test}" PROPERTIES TIMEOUT 60)
endif()

# These go over 30 seconds when GitHub's computer is slow.
foreach(
  slow_test IN
  ITEMS "concurrent CardStore operations on one project keep the Git repo intact"
        "A pull that stops anywhere loses nothing"
        "An encrypted pull that stops anywhere loses nothing"
        "A pull with Windows line endings that stops anywhere loses nothing"
        "A push after a pull that stopped sends nothing unsettled"
        "A card saved after a pull that stopped is kept"
        "A Home that syncs becomes part of another, and its other devices follow"
        "A card saved while Homes become one doesn't leave the other devices behind"
        "A small message that is much work to unpack is refused"
        "A restored project becomes the real one"
        "A project can be stopped becoming the real one"
)
  list(FIND holder_core_tests_TESTS "${slow_test}" slow_test_index)
  if(NOT slow_test_index EQUAL -1)
    set_tests_properties("${slow_test}" PROPERTIES TIMEOUT 120)
  endif()
endforeach()

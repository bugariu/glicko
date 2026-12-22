# unit tests, no test framework needed; run with "ctest --test-dir <dir>"
add_executable(tst_glicko tst_glicko.cpp)
target_link_libraries(tst_glicko PRIVATE glicko::glicko)
# expected result of getVersion()
target_compile_definitions(tst_glicko PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
target_compile_options(tst_glicko PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -pedantic>)
set_target_properties(tst_glicko PROPERTIES COMPILE_WARNING_AS_ERROR ON)
add_test(NAME tst_glicko COMMAND tst_glicko)

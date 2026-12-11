# core_check: every plugin core, run the way a desktop host runs it (see core_check.cpp).
add_executable(auxiox_core_check core_check.cpp)
target_compile_features(auxiox_core_check PRIVATE cxx_std_17)
foreach(P IN LISTS AUXIOX_PLUGINS)
  target_link_libraries(auxiox_core_check PRIVATE Auxiox::${P}Core)
  target_compile_definitions(auxiox_core_check PRIVATE AUXIOX_HAS_${P}=1)
endforeach()
add_test(NAME core_check COMMAND auxiox_core_check)

# On an Apple Silicon Mac, also run the Intel half of the universal binary under Rosetta,
# so an Intel studio Mac gets a tested build too.
if(APPLE AND CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "arm64" AND "x86_64" IN_LIST CMAKE_OSX_ARCHITECTURES)
  add_test(NAME core_check_x86_64 COMMAND arch -x86_64 $<TARGET_FILE:auxiox_core_check>)
endif()

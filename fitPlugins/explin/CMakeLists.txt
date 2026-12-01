
add_library( explin SHARED "explin.c" )
target_link_libraries( explin GSL::gsl)
if(NOT MSVC)
  target_link_libraries( explin m) # MSVC has no separate libm
endif()


add_library( fitRational0 SHARED "fitRational0.cpp" )
target_link_libraries( fitRational0 GSL::gsl)
if(NOT MSVC)
  target_link_libraries( fitRational0 m) # MSVC has no separate libm
endif()

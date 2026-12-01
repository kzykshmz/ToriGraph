
add_library( fitRational1 SHARED "fitRational1.cpp" )
target_link_libraries( fitRational1 GSL::gsl)
if(NOT MSVC)
  target_link_libraries( fitRational1 m) # MSVC has no separate libm
endif()

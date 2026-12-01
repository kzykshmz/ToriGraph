
add_library( planck_wavelength SHARED "planck_wavelength.c" )
target_link_libraries( planck_wavelength GSL::gsl)
if(NOT MSVC)
  target_link_libraries( planck_wavelength m) # MSVC has no separate libm
endif()

add_library( scidavis_symreg SHARED
  scidavis_symreg.cpp
  scidavis_symreg.h
)

set_target_properties( scidavis_symreg PROPERTIES
  PREFIX ""
  CXX_STANDARD 17
  CXX_STANDARD_REQUIRED ON
)

target_link_libraries( scidavis_symreg PRIVATE GSL::gsl GSL::gslcblas )

if( NOT MSVC )
  target_compile_options( scidavis_symreg PRIVATE -O3 -fno-math-errno )
endif()

if( WIN32 )
  install( TARGETS scidavis_symreg RUNTIME DESTINATION . )
else()
  install( TARGETS scidavis_symreg LIBRARY DESTINATION lib )
endif()

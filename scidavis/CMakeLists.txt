set( RESOURCES
  "appicons.qrc"
  "icons.qrc"
  )

if( WIN32 )
  list( APPEND RESOURCES "scidavis.rc" )
endif()

# Translation Files
# Copying these into the build directory is intended to prevent these
# files from being overwritten by lupdate
file( REMOVE_RECURSE ./translations-copy)
# ToriGraph ships English (source strings) and Japanese only.
set(languages ja)
foreach(i ${languages})
   file( COPY translations/scidavis_${i}.ts DESTINATION ./translations-copy )
   list(APPEND TS_FILES "${CMAKE_CURRENT_BINARY_DIR}/translations-copy/scidavis_${i}.ts")
endforeach()

qt5_create_translation( QM_FILES "${CMAKE_SOURCE_DIR}/libscidavis" ${TS_FILES} )

#set( MACOSX_BUNDLE_PLIST scidavis/scidavis.app/Contents/Info.plist )
#set( MACOSX_BUNDLE_ICON scidavis/scidavis.app/Contents/Resources/scidavis.icns )

add_executable( scidavis
  WIN32
#  MACOSX_BUNDLE
  "src/main.cpp"
  "${RESOURCES}"
  "${QM_FILES}"
  )
set_target_properties( scidavis PROPERTIES OUTPUT_NAME "ToriGraph" )

# SciDAVis expects qm files to be in the translations directory. qt5_create_translation puts them somewhere else
add_custom_command(TARGET scidavis POST_BUILD COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/translations" COMMAND ${CMAKE_COMMAND} -E copy_if_different ${QM_FILES} "${CMAKE_CURRENT_BINARY_DIR}/translations")
if( WIN32 )
  file(GLOB TORIGRAPH_RUNTIME_DLLS
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libomp.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libiomp5md.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/tbb12.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/zlib1.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/zlib.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/freetype.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/harfbuzz.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/graphite2.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/glib-2.0-0.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/intl-8.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/iconv.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/charset.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/pcre2-8.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/pcre2-16.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/icudt*.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/icuin*.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/icuuc*.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/liblzma.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libzstd.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/zstd.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libbz2.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libexpat.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/sqlite3.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/turbojpeg.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/jpeg8.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libpng16.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/gsl-28.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libcblas.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libblas.dll"
    # Local developer environments may use an MKL-backed libblas/libcblas, which loads
    # mkl_rt at run time. Copy it so build/scidavis runs; release packages refuse MKL
    # (scripts/build-windows-installer.ps1) and CI uses netlib BLAS.
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/mkl_*.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/muparser.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libcrypto-3-x64.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/libssl-3-x64.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/vcruntime140*.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/msvcp140*.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/vcomp140.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/concrt140.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5Core_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5Gui_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5Widgets_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5Svg_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5Network_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5PrintSupport_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5Xml_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5OpenGL_conda.dll"
    "${CMAKE_SOURCE_DIR}/.deps/Library/bin/Qt5Pdf_conda.dll"
  )
  if( TORIGRAPH_RUNTIME_DLLS )
    add_custom_command(TARGET scidavis POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TORIGRAPH_RUNTIME_DLLS} "${CMAKE_CURRENT_BINARY_DIR}"
    )
  endif()
  if( TORIGRAPH_ASAN_RUNTIME_DLL )
    add_custom_command(TARGET scidavis POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${TORIGRAPH_ASAN_RUNTIME_DLL}" "${CMAKE_CURRENT_BINARY_DIR}"
    )
  endif()
endif()

if( WIN32 )
  target_compile_definitions( scidavis PUBLIC
    TS_PATH="${CMAKE_INSTALL_PREFIX}/translations"
    DOC_PATH="${CMAKE_INSTALL_PREFIX}"
    PLUGIN_PATH="${CMAKE_INSTALL_PREFIX}/fitPlugins"
    )
else()
  target_compile_definitions( scidavis PUBLIC
     TS_PATH="${CMAKE_INSTALL_DATAROOTDIR}/scidavis/translations"
     DOC_PATH="${CMAKE_INSTALL_DOCDIR}/scidavis"
     PLUGIN_PATH="${CMAKE_INSTALL_LIBDIR}/scidavis/plugins"
    )
endif()

target_link_libraries( scidavis libscidavis )

if( MULTI_CONFIG )
  target_include_directories( scidavis PRIVATE
    "${CMAKE_BINARY_DIR}/libscidavis/libscidavis_autogen/include_$<CONFIG>"
    )
else()
  target_include_directories( scidavis PRIVATE
    "${CMAKE_BINARY_DIR}/libscidavis/libscidavis_autogen/include"
    )
endif()

if (NOT CMAKE_CROSS_COMPILING)
    if( WIN32 )
      install( TARGETS scidavis RUNTIME DESTINATION . )
      install( FILES ${QM_FILES} DESTINATION translations )
    else()
      install( TARGETS scidavis RUNTIME DESTINATION bin  BUNDLE DESTINATION .)
      install( FILES ${QM_FILES}  DESTINATION share/scidavis/translations )
      install( SCRIPT bundle.cmake)
      
endif()
    
    if( RUNTIME_DIR )
      set( EXCLUDE_DLL "system32/*" "shell32*" "kernel32*" )
      install( CODE "
        file( GET_RUNTIME_DEPENDENCIES
          RESOLVED_DEPENDENCIES_VAR RESOLVED_DEPENDENCIES
          UNRESOLVED_DEPENDENCIES_VAR UNRESOLVED_DEPENDENCIES
          CONFLICTING_DEPENDENCIES_PREFIX CONFLICTING_DEPENDENCIES
          EXECUTABLES \"\${CMAKE_INSTALL_PREFIX}/ToriGraph.exe\"
          DIRECTORIES \"${RUNTIME_DIR}\"
          POST_EXCLUDE_REGEXES ${EXCLUDE_DLL}
          )
        foreach( lib \${RESOLVED_DEPENDENCIES} )
          execute_process(
            COMMAND \"${CMAKE_COMMAND}\" -E
            copy \${lib} \"\${CMAKE_INSTALL_PREFIX}\"
            )
        endforeach()
        ")
    endif()
    
    if( WIN32 )
      set( CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION . )
      include(Windeployqt)
      windeployqt( scidavis . )
    endif()
    
    # Icons
    
    if( UNIX )
      install( FILES icons/scidavis.svg DESTINATION share/icons/hicolor/scalable/apps )
    
      foreach( res IN ITEMS 16 22 32 48 64 128 )
        install( FILES icons/hicolor-${res}/scidavis.png
          DESTINATION share/icons/hicolor/${res}x${res}/apps )
      endforeach()
    
      foreach( res IN ITEMS 16 22 32 )
        install( FILES icons/locolor-${res}/scidavis.png
          DESTINATION share/icons/locolor/${res}x${res}/apps )
      endforeach()
    endif()
    
    # Application Files
    if( UNIX )
      install( FILES scidavis.desktop DESTINATION share/applications )
      install( FILES scidavis.xml DESTINATION share/mime/packages )
      install( FILES scidavis.1 DESTINATION share/man/man1 )
      configure_file( scidavis.appdata.xml.in "${CMAKE_CURRENT_BINARY_DIR}/scidavis.appdata.xml" @ONLY )
      install( FILES "${CMAKE_CURRENT_BINARY_DIR}/scidavis.appdata.xml" DESTINATION share/metainfo )
      install( FILES x-sciprj.desktop DESTINATION share/mimelnk/application )
    endif()
    
endif()

if( WIN32 )
  set( OLE_TEST_SRCS
    "src/ole_test.cpp"
    "src/ole_test_suites_36_46.cpp"
    "src/ole_test_suites_47_52.cpp"
    "src/ole_test_suites_53_63.cpp"
    "src/ole_test_suites_64_72.cpp"
    "src/ole_test_suites_73_78.cpp"
    "src/ole_test_suites_79.cpp"
    "src/ole_test_suites_80.cpp"
    "src/ole_test_suites_81.cpp"
    "src/ole_test_suites_82.cpp"
    "src/ole_test_suites_83.cpp"
    "src/ole_test_suites_84.cpp"
    "src/ole_test_suites_85.cpp"
    "src/ole_test_suites_86.cpp"
    "src/ole_test_suites_87.cpp"
    "src/ole_test_suites_88.cpp"
    "src/ole_test_suites_89.cpp"
    "src/ole_test_suites_90.cpp"
    "src/ole_test_suites_91.cpp"
    "src/ole_test_suites_92.cpp"
    "src/ole_test_suites_93.cpp"
    "src/ole_test_suites_94.cpp"
    "src/ole_test_suites_95.cpp"
    "src/ole_test_suites_96.cpp"
    "src/ole_test_suites_97.cpp"
    "src/ole_test_suites_98.cpp"
    "src/ole_test_suites_99.cpp"
    "src/ole_test_suites_100.cpp"
    "src/ole_test_suites_101.cpp"
    "src/ole_test_suites_102.cpp"
    "src/ole_test_suites_103.cpp"
    "src/ole_test_suites_104.cpp"
    "src/ole_test_suites_105.cpp"
    "src/ole_test_suites_106.cpp"
    "src/ole_test_suites_107.cpp"
    "src/ole_test_suites_108.cpp"
    "src/ole_test_suites_109.cpp"
    "src/ole_test_suites_110.cpp"
    "src/ole_test_suites_111.cpp"
    "src/ole_test_suites_112.cpp"
    "src/ole_test_suites_113.cpp"
    "src/ole_test_suites_114.cpp"
    "src/ole_test_suites_115.cpp"
    "src/ole_test_suites_116.cpp"
    "src/ole_test_suites_117.cpp"
    "src/ole_test_suites_118.cpp"
    "src/ole_test_suites_119.cpp"
    "src/ole_test_suites_120.cpp"
    "src/ole_test_suites_121.cpp"
    "src/ole_test_suites_122.cpp"
    "src/ole_test_suites_123.cpp"
    "src/ole_test_suites_124.cpp"
    "src/ole_test_suites_125.cpp"
    "src/ole_test_suites_126.cpp"
    "src/ole_test_suites_127.cpp"
    "src/ole_test_suites_128.cpp"
    "src/ole_test_suites_129.cpp"
    "src/ole_test_suites_130.cpp"
    "src/ole_test_suites_131.cpp"
    "src/ole_test_suites_132.cpp"
    "src/ole_test_suites_133.cpp"
    "src/ole_test_suites_134.cpp"
    "src/ole_test_suites_135.cpp"
    "src/ole_test_suites_136.cpp"
    "src/ole_test_suites_137.cpp"
    "src/ole_test_suites_138.cpp"
    "src/ole_test_suites_139.cpp"
    "src/ole_test_suites_141.cpp"
    "src/ole_test_suites_142.cpp"
    "src/ole_test_suites_143.cpp"
    "src/ole_test_suites_144.cpp"
    "src/ole_test_suites_145.cpp"
    "src/ole_test_suites_146.cpp"
    "src/ole_test_suites_147.cpp"
    "src/ole_test_suites_148.cpp"
    "src/ole_test_suites_149.cpp"
    "src/ole_test_suites_150.cpp"
    "src/ole_test_suites_151.cpp"
    "src/ole_test_suites_152.cpp"
    "src/ole_test_suites_153.cpp"
    "src/ole_test_suites_154.cpp"
    "src/ole_test_suites_155.cpp"
    "src/ole_test_suites_156.cpp"
    "src/ole_test_suites_157.cpp"
    "src/ole_test_suites_158.cpp"
    "src/ole_test_suites_159.cpp"
    "src/ole_test_suites_160.cpp"
    "src/ole_test_suites_161.cpp"
    "src/ole_test_suites_162.cpp"
    "src/ole_test_suites_163.cpp"
    "src/ole_test_suites_164.cpp"
    "src/ole_test_suites_165.cpp"
    "src/ole_test_suites_166.cpp"
    "src/ole_test_suites_169.cpp"
    "src/ole_test_suites_170.cpp"
    "src/ole_test_suites_167.cpp"
    "src/ole_test_suites_171.cpp"
    "src/ole_test_suites_168.cpp"
    "src/ole_test_suites_172.cpp"
    "src/ole_test_suites_173.cpp"
    "src/ole_test_suites_174.cpp"
    "src/ole_test_suites_175.cpp"
    "src/ole_test_suites_176.cpp"
    "src/ole_test_suites_177.cpp"
    "src/ole_test_suites_178.cpp"
    "src/ole_test_suites_180.cpp"
    "src/ole_test_suites_179.cpp"
    "src/ole_test_suites_181.cpp"
    "src/ole_test_suites_182.cpp"
    "src/ole_test_suites_183.cpp"
    "src/ole_test_suites_184.cpp"
    "src/ole_test_suites_185.cpp"
    "src/ole_test_suites_186.cpp"
    "src/ole_test_suites_187.cpp"
    "src/ole_test_suites_188.cpp"
    "src/ole_test_suites_189.cpp"
    "src/ole_test_suites_190.cpp"
    "src/ole_test_suites_191.cpp"
    "src/ole_test_suites_192.cpp"
    "src/ole_test_suites_193.cpp"
    "src/ole_test_suites_194.cpp"
    "src/ole_test_suites_195.cpp"
    "src/ole_test_suites_196.cpp"
    "src/ole_test_suites_197.cpp"
    "src/ole_test_suites_198.cpp"
    "src/ole_test_suites_199.cpp"
    "src/ole_test_suites_200.cpp"
    "src/ole_test_suites_201.cpp"
    "src/ole_test_suites_202.cpp"
    "src/ole_test_suites_203.cpp"
    "src/ole_test_suites_204.cpp"
    "src/ole_test_suites_205.cpp"
    "src/ole_test_suites_206.cpp"
    "src/ole_test_suites_207.cpp"
    "src/ole_test_suites_208.cpp"
    "src/ole_test_suites_209.cpp"
    "src/ole_test_suites_210.cpp"
    "src/ole_test_suites_211.cpp"
    "src/ole_test_suites_212.cpp"
    "src/ole_test_suites_213.cpp"
    "src/ole_test_suites_214.cpp"
    "src/ole_test_suites_215.cpp"
    "src/ole_test_suites_216.cpp"
    "src/ole_test_suites_217.cpp"
    "src/ole_test_suites_218.cpp"
    "src/ole_test_suites_219.cpp"
    "src/ole_test_suites_220.cpp"
    "src/ole_test_suites_221.cpp"
    "src/ole_test_suites_222.cpp"
    "src/ole_test_suites_223.cpp"
    "src/ole_test_suites_224.cpp"
    "src/ole_test_suites_225.cpp"
    "src/ole_test_suites_226.cpp"
    "src/ole_test_suites_227.cpp"
    "src/ole_test_suites_228.cpp"
    "src/ole_test_suites_229.cpp"
    "src/ole_test_suites_230.cpp"
    "src/ole_test_suites_231.cpp"
    "src/ole_test_suites_232.cpp"
    "src/ole_test_suites_233.cpp"
    "src/ole_test_suites_234.cpp"
    "src/ole_test_suites_235.cpp"
    "src/ole_test_suites_236.cpp"
    "src/ole_test_suites_237.cpp"
    "src/ole_test_suites_243.cpp"
    "src/ole_test_suites_244.cpp"
    "src/ole_test_suites_245.cpp"
    "src/ole_test_suites_246.cpp"
    "src/ole_test_suites_247.cpp"
    "src/ole_test_suites_248.cpp"
    "src/ole_test_suites_249.cpp"
    "src/ole_test_suites_250.cpp"
    "src/ole_test_common.h"
  )
  add_executable( scidavis_ole_test ${OLE_TEST_SRCS} "${RESOURCES}" )
  target_link_libraries( scidavis_ole_test libscidavis )
  # Suites 222 and 223 load this fit plugin.
  add_dependencies( scidavis_ole_test explin )
  target_include_directories( scidavis_ole_test PRIVATE "${CMAKE_BINARY_DIR}/libscidavis/libscidavis_autogen/include" "${CMAKE_SOURCE_DIR}/libscidavis/src" )
  if( TORIGRAPH_ENABLE_PCH )
    target_precompile_headers( scidavis_ole_test PRIVATE
      "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/src/ole_test_common.h>"
    )
  endif()
  if( TORIGRAPH_RUNTIME_DLLS )
    add_custom_command(TARGET scidavis_ole_test POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TORIGRAPH_RUNTIME_DLLS} "${CMAKE_CURRENT_BINARY_DIR}"
    )
  endif()
  if( TORIGRAPH_ASAN_RUNTIME_DLL )
    add_custom_command(TARGET scidavis_ole_test POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${TORIGRAPH_ASAN_RUNTIME_DLL}" "${CMAKE_CURRENT_BINARY_DIR}"
    )
  endif()

  # Register modular regression suites (36..139 and 141..148; 54 and 140 were never allocated) with CTest
  set( _ole_suite_ids )
  foreach( _sid RANGE 36 139 )
    list( APPEND _ole_suite_ids ${_sid} )
  endforeach()
  list( APPEND _ole_suite_ids 141 142 143 144 145 146 147 148 149 150 151 152 153 154 155 156 157 158 159 160 161 162 163 164 165 166 167 168 169 170 171 172 173 174 175 176 177 178 179 180 181 182 183 184 185 186 187 188 189 190 191 192 193 194 195 196 197 198 199 200 201 202 203 204 205 206 207 208 209 210 211 212 213 214 215 216 217 218 219 220 221 222 223 224 225 226 227 228 229 230 231 232 233 234 235 236 237 238 239 240 241 242 243 244 245 246 247 248 249 250 )
  foreach( _sid IN LISTS _ole_suite_ids )
    if( NOT _sid EQUAL 54 )
      add_test(
        NAME "ole_suite_${_sid}"
        COMMAND scidavis_ole_test "--suite=${_sid}"
      )
      set_tests_properties( "ole_suite_${_sid}" PROPERTIES
        ENVIRONMENT "QT_OPENGL=software;TORIGRAPH_NO_OLE_REGISTER=1"
        RESOURCE_LOCK "win32_ole_clipboard"
      )
    endif()
  endforeach()
endif()

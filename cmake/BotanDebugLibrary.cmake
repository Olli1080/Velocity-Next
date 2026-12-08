# vcpkg's Botan package names the release library only, so an MSVC Debug build linked it and failed with LNK2038
# (_ITERATOR_DEBUG_LEVEL, RuntimeLibrary). The debug library lies in vcpkg's debug folder beside it. Include after
# find_package(Botan).
if(MSVC AND TARGET botan::botan-static)
  get_target_property(_botan_library botan::botan-static IMPORTED_LOCATION)
  get_filename_component(_botan_name "${_botan_library}" NAME)
  get_filename_component(_botan_prefix "${_botan_library}" DIRECTORY)
  get_filename_component(_botan_prefix "${_botan_prefix}" DIRECTORY)
  if(EXISTS "${_botan_prefix}/debug/lib/${_botan_name}")
    set_target_properties(botan::botan-static PROPERTIES
      IMPORTED_LOCATION_DEBUG "${_botan_prefix}/debug/lib/${_botan_name}")
  endif()
endif()

# Copies every file in SRC to DST unless DST already has a file with that name.
file(GLOB files RELATIVE "${SRC}" "${SRC}/*")
file(MAKE_DIRECTORY "${DST}")
foreach(f ${files})
    if(NOT EXISTS "${DST}/${f}")
        file(COPY "${SRC}/${f}" DESTINATION "${DST}")
    endif()
endforeach()

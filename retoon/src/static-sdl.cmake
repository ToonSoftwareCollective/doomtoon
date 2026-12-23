# SDL2 and SDL2_mixer as the static libraries in ${STAGE}, for Chocolate Doom
foreach(p SDL2 SDL2_mixer PNG SampleRate FluidSynth)
	set(CMAKE_DISABLE_FIND_PACKAGE_${p} TRUE)
endforeach()
add_library(SDL2::SDL2 INTERFACE IMPORTED GLOBAL)
set_target_properties(SDL2::SDL2 PROPERTIES
	INTERFACE_INCLUDE_DIRECTORIES "${STAGE}/include/SDL2"
	INTERFACE_LINK_LIBRARIES "${STAGE}/lib/libSDL2.a;${SDL_LIBS}")
add_library(SDL2::SDL2main INTERFACE IMPORTED GLOBAL)
add_library(SDL2_mixer::SDL2_mixer INTERFACE IMPORTED GLOBAL)
set_target_properties(SDL2_mixer::SDL2_mixer PROPERTIES
	INTERFACE_LINK_LIBRARIES "${STAGE}/lib/libSDL2_mixer.a;SDL2::SDL2")

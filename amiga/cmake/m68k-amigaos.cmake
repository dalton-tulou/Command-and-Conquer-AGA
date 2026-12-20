# CMake toolchain file for m68k-amigaos-gcc (amiga-gcc), target 68060 with FPU.
#
#   cmake -S . -B build-m68k -DCMAKE_TOOLCHAIN_FILE=amiga/cmake/m68k-amigaos.cmake \
#         -DSDL1=ON -DSDL2=OFF -DOPENAL=OFF -DNETWORKING=ON -DAMIGA_PROTO=ON \
#         -DBUILD_VANILLARA=OFF
#
# AMIGA_GCC_PREFIX points at the toolchain install: m68k-amigaos-gcc 16.2 (AmigaDev
# 16.2-rc27), default ~/opt/amiga-gcc/16.2-rc27. It has no SDL: AMIGA_SDL_PREFIX points
# at SDL 1.2 built with it (default ~/dev/tools/sdl12-gcc16, lib/ and include/SDL/).

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR m68k)

if(NOT AMIGA_GCC_PREFIX)
    set(AMIGA_GCC_PREFIX "$ENV{HOME}/opt/amiga-gcc/16.2-rc27")
endif()

set(CMAKE_C_COMPILER "${AMIGA_GCC_PREFIX}/bin/m68k-amigaos-gcc")
set(CMAKE_CXX_COMPILER "${AMIGA_GCC_PREFIX}/bin/m68k-amigaos-g++")
set(CMAKE_AR "${AMIGA_GCC_PREFIX}/bin/m68k-amigaos-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "${AMIGA_GCC_PREFIX}/bin/m68k-amigaos-ranlib" CACHE FILEPATH "")

# Selects the libm020/libm881 multilib (built for -m68020-60, hard float).
set(AMIGA_CPU_FLAGS "-m68060 -mhard-float")
# AMIGA_LOG: errors, warnings and info go to the log (see common/debugstring.h).
set(AMIGA_FLAGS "${AMIGA_CPU_FLAGS} -noixemul -DAMIGA_LOG -DLOGGING_LEVEL=4")

set(CMAKE_C_FLAGS_INIT "${AMIGA_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${AMIGA_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${AMIGA_CPU_FLAGS} -noixemul")

set(CMAKE_FIND_ROOT_PATH "${AMIGA_GCC_PREFIX}/m68k-amigaos")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# SDL 1.2 (amiga-gcc's libSDL12 project) built with the same compiler.
if(NOT AMIGA_SDL_PREFIX)
    set(AMIGA_SDL_PREFIX "$ENV{HOME}/dev/tools/sdl12-gcc16")
endif()
set(SDL_INCLUDE_DIR "${AMIGA_SDL_PREFIX}/include/SDL" CACHE PATH "")
set(SDL_LIBRARY "${AMIGA_SDL_PREFIX}/lib/libSDL.a" CACHE FILEPATH "")

set(AMIGAOS TRUE)

cmake_minimum_required(VERSION 3.16)
project(fellasim C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()

option(FELLASIM_GUI "Build the SDL3 window" ON)
set(FELLASIM_CPU "simak65" CACHE STRING "CPU core: src/cpu_<name>.c is used")
message(STATUS "CPU core: ${FELLASIM_CPU}")

# CPU core. A new one needs only src/cpu_<name>.c and, if it's a library, a
# branch that adds its sources here.
add_library(cpu STATIC src/cpu_${FELLASIM_CPU}.c)
if(FELLASIM_CPU STREQUAL "simak65")
	set(SIMAK65_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simak65)
	# Only if it's missing, not to undo local changes in the submodule
	if(NOT EXISTS ${SIMAK65_DIR}/include/simak65.h)
		message(STATUS "Downloading the simak65 submodule")
		find_package(Git REQUIRED)
		execute_process(
			COMMAND ${GIT_EXECUTABLE} submodule update --init -- ${SIMAK65_DIR}
			WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
			RESULT_VARIABLE SIMAK65_RESULT
		)
		if(NOT SIMAK65_RESULT EQUAL 0 OR NOT EXISTS ${SIMAK65_DIR}/include/simak65.h)
			message(FATAL_ERROR "Can't download the simak65 submodule. Get it with "
				"'git submodule update --init sim/third_party/simak65' or use another "
				"core with -DFELLASIM_CPU=qe6502")
		endif()
	endif()
	target_sources(cpu PRIVATE
		${SIMAK65_DIR}/src/addrmode.c
		${SIMAK65_DIR}/src/alu.c
		${SIMAK65_DIR}/src/decoder.c
		${SIMAK65_DIR}/src/exec.c
		${SIMAK65_DIR}/src/simak65.c
	)
	target_include_directories(cpu PRIVATE ${SIMAK65_DIR}/include)
	# Fatal errors only, warnings about the simulated program would flood the terminal
	target_compile_definitions(cpu PRIVATE LOG_LEVEL=1)
elseif(FELLASIM_CPU STREQUAL "qe6502")
	target_sources(cpu PRIVATE third_party/qe6502/src/qe6502.c)
	target_include_directories(cpu PRIVATE third_party/qe6502/include)
	target_compile_definitions(cpu PRIVATE QE6502_NO_ABI)
endif()

# Font ROM is taken from the hardware part of the repository
set(FONT_ROM ${CMAKE_CURRENT_SOURCE_DIR}/../vga/font/rom.bin)
set(FONT_C ${CMAKE_CURRENT_BINARY_DIR}/font_rom.c)
add_custom_command(
	OUTPUT ${FONT_C}
	COMMAND ${CMAKE_COMMAND} -DINPUT=${FONT_ROM} -DOUTPUT=${FONT_C}
		-P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/font.cmake
	DEPENDS ${FONT_ROM} cmake/font.cmake
	VERBATIM
)

# Everything but the user interface
add_library(machine STATIC
	src/acia.c
	src/debugger.c
	src/eeprom.c
	src/keyboard.c
	src/machine.c
	src/serial.c
	src/vga.c
	src/via.c
	${FONT_C}
)
target_include_directories(machine PUBLIC src)
target_compile_options(machine PRIVATE -Wall -Wextra)
target_link_libraries(machine PUBLIC cpu)

add_executable(fellasim src/main.c)
target_compile_options(fellasim PRIVATE -Wall -Wextra)
target_link_libraries(fellasim PRIVATE machine)

if(FELLASIM_GUI)
	find_package(SDL3 QUIET CONFIG)
	if(NOT SDL3_FOUND)
		message(STATUS "SDL3 is not installed, it will be downloaded and built")
		include(FetchContent)
		set(SDL_SHARED OFF CACHE BOOL "" FORCE)
		set(SDL_STATIC ON CACHE BOOL "" FORCE)
		set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
		FetchContent_Declare(SDL3
			GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
			GIT_TAG release-3.4.22
			GIT_SHALLOW ON
		)
		FetchContent_MakeAvailable(SDL3)
	endif()
	target_sources(fellasim PRIVATE src/gui.c)
	target_compile_definitions(fellasim PRIVATE FELLASIM_GUI)
	target_link_libraries(fellasim PRIVATE SDL3::SDL3)
endif()

enable_testing()
add_subdirectory(tests)

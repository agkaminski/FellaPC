add_executable(test_devices test_devices.c)
target_compile_options(test_devices PRIVATE -Wall -Wextra)
target_link_libraries(test_devices PRIVATE machine)
add_test(NAME devices COMMAND test_devices)

add_executable(test_machine test_machine.c)
target_compile_options(test_machine PRIVATE -Wall -Wextra)
target_link_libraries(test_machine PRIVATE machine)
add_test(NAME machine COMMAND test_machine)

# WAI, STP and other instructions that the NMOS 6502 doesn't have
if(FELLASIM_CPU STREQUAL "qe6502")
	add_executable(test_65c02 test_65c02.c)
	target_compile_options(test_65c02 PRIVATE -Wall -Wextra)
	target_link_libraries(test_65c02 PRIVATE machine)
	add_test(NAME 65c02 COMMAND test_65c02)
endif()

# Runs a 64 KiB test image, e.g. Klaus Dormann's 6502_functional_test.bin
add_executable(cpu_image cpu_image.c)
target_compile_options(cpu_image PRIVATE -Wall -Wextra)
target_link_libraries(cpu_image PRIVATE cpu)

set(FELLASIM_DORMANN_DIR "" CACHE PATH "Directory with binaries of Klaus Dormann's 6502 tests")
if(FELLASIM_DORMANN_DIR)
	add_test(NAME cpu_6502 COMMAND cpu_image
		${FELLASIM_DORMANN_DIR}/6502_functional_test.bin 0x0400 0x3469)
	if(FELLASIM_CPU STREQUAL "qe6502")
		add_test(NAME cpu_65c02 COMMAND cpu_image
			${FELLASIM_DORMANN_DIR}/65C02_extended_opcodes_test.bin 0x0400 0x24f1)
	endif()
endif()

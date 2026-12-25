# Converts the font ROM image to a C array
file(READ ${INPUT} DATA HEX)
string(LENGTH "${DATA}" LENGTH)
if(NOT LENGTH EQUAL 16384)
	message(FATAL_ERROR "${INPUT}: expected 8192 bytes")
endif()
string(REGEX REPLACE "(................................)" "\\1\n" DATA "${DATA}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," DATA "${DATA}")
file(WRITE ${OUTPUT} "#include \"font.h\"\n\nconst uint8_t font_rom[VGA_FONT_SIZE] = {\n${DATA}};\n")

# Turns a binary file into a C++ source file. Usage:
#   cmake -DIN=file -DOUT=file.cpp -DNAME=symbol -P EmbedFile.cmake
file(READ "${IN}" hex HEX)
string(LENGTH "${hex}" n)
math(EXPR n "${n} / 2")
string(REGEX REPLACE "(..)" "0x\\1," bytes "${hex}")
file(WRITE "${OUT}" "extern const unsigned char ${NAME}Data[];\nextern const unsigned ${NAME}Size;\nconst unsigned char ${NAME}Data[] = {${bytes}};\nconst unsigned ${NAME}Size = ${n};\n")

# Usage: cmake -DPREFIX=a.glsl -DSRC=b.frag -DOUT=out.frag -P concat_shader.cmake
file(READ "${PREFIX}" prefix_text)
file(READ "${SRC}" src_text)
file(WRITE "${OUT}" "${prefix_text}\n#line 1\n${src_text}")

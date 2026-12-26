# Runs make_fixture.py with a seeded fault and passes only if Blender exits non-zero AND the output
# contains the expected QC message. Used by the blender.fault_exit test (tests/CMakeLists.txt).
#   cmake -DBLENDER=<exe> -DSCRIPT=<make_fixture.py> -DFAULT=<name> -DOUT=<glb> -DEXPECT=<regex> -P expect_fail.cmake
file(REMOVE "${OUT}")
execute_process(
    COMMAND "${BLENDER}" -b --factory-startup --python-exit-code 1 --python "${SCRIPT}" -- --fault ${FAULT} --out "${OUT}"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
string(REGEX MATCHALL "(ERROR|WARNING) [^\n]*" issues "${out}")
string(REPLACE ";" "\n" issues "${issues}")
message("${issues}")
if(code EQUAL 0)
    message(FATAL_ERROR "fault '${FAULT}' exported without a QC error")
endif()
if(NOT out MATCHES "${EXPECT}")
    message(FATAL_ERROR "fault '${FAULT}': exit code ${code}, but no message matching '${EXPECT}'\n${out}\n${err}")
endif()
if(EXISTS "${OUT}")
    message(FATAL_ERROR "fault '${FAULT}': a .glb was written despite the QC error")
endif()
message("fault '${FAULT}' blocked as expected (exit code ${code})")

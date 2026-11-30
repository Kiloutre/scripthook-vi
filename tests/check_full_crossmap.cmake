execute_process(
  COMMAND "${SCANNER}" "${EXE}" --crossmap "${CROSSMAP}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE diagnostics)

if(NOT result STREQUAL "0")
  message(FATAL_ERROR "Crossmap scanner failed (${result}).\n${output}${diagnostics}")
endif()

if(NOT output MATCHES "(^|\n)crossmap: 6829 entries match the exe, 0 do not(\r?\n|$)" OR
   "${output}${diagnostics}" MATCHES "entries without a valid rva/id were skipped")
  message(FATAL_ERROR "Expected 6,829 matching crossmap entries with zero skips.\n${output}${diagnostics}")
endif()

message(STATUS "Verified 6,829 crossmap entries with zero skips.")

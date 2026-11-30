# The windowed run on a device that is removed for real in the middle of it (K10 review B2: a destructor that throws on a lost device ended the run in std::terminate, a crash dump and "Kamata crashed" instead of the
# device-lost report). `kamata --race --hidden --remove-device-at N` removes the device after N pictures; the run must end as a lost device: exit code 2 (the error code, not a crash code), the failure described by
# `describeFailure` as a loss ("the graphics device: ..." with the RHI's report of the loss, which only a lost device has), and no crash. Exit 77 (skipped) when no disc is named or no adapter can run it.
#   -DKAMATA=<exe> -DWORK=<dir> [-DADAPTER=<name>]
if(NOT DEFINED ENV{KAMATA_DISC_CHD} AND NOT DEFINED ENV{KAMATA_DISC_FOLDER})
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
file(MAKE_DIRECTORY "${WORK}")
set(_adapter_args "")
if(ADAPTER)
  set(_adapter_args --adapter "${ADAPTER}")
endif()

execute_process(COMMAND "${KAMATA}" --race --hidden --rate 240 --ticks 120 --remove-device-at 30 ${_adapter_args}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
message(STATUS "exit ${_rc}\n${_out}${_err}")
if(_err MATCHES "no graphics device:")
  message(STATUS "no adapter could run the renderer: skipped")
  cmake_language(EXIT 77)
endif()
if(NOT _rc EQUAL 2)
  message(FATAL_ERROR "a run whose device was removed must end with the error exit code 2 (a crash or terminate gives another): ${_rc}")
endif()
if(NOT _err MATCHES "kamata: the graphics device: ")
  message(FATAL_ERROR "the failure was not reported as the device's (rhi::Error through guarded): ${_err}")
endif()
if(NOT _err MATCHES "the device was lost")
  message(FATAL_ERROR "the report of the loss (the RHI's, only a lost device has one) is not in the log: ${_err}")
endif()
if(_err MATCHES "internal error:")
  message(FATAL_ERROR "the loss was taken for an internal error: ${_err}")
endif()

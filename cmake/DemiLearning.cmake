# Native episode execution is shared by C++ qualification and the optional
# Python adapter; Python is never a runtime dependency of shipped games.
if(NOT ANDROID)
  add_library(demi-learning STATIC
    src/demi/learning/EpisodeEnvironment.cpp
    src/demi/learning/EpisodeSpaces.cpp)
  target_link_libraries(demi-learning PUBLIC demi-runtime-lib)
endif()

if(DEMI_BUILD_LEARNING)
  if(ANDROID)
    message(FATAL_ERROR "The Python learning bridge is a desktop developer tool")
  endif()
  find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Module)
  foreach(command_target demi demi-server)
    target_compile_definitions(${command_target} PRIVATE
      DEMI_LEARNING_PYTHON="${Python3_EXECUTABLE}")
  endforeach()
  execute_process(COMMAND "${Python3_EXECUTABLE}" -m pybind11 --cmakedir
    OUTPUT_VARIABLE demi_pybind11_directory
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE demi_pybind11_result)
  if(NOT demi_pybind11_result EQUAL 0)
    message(FATAL_ERROR "Install pybind11 into the selected Python3 interpreter")
  endif()
  find_package(pybind11 CONFIG REQUIRED PATHS "${demi_pybind11_directory}" NO_DEFAULT_PATH)
  pybind11_add_module(_demi_learning src/python/learning_module.cpp)
  target_link_libraries(_demi_learning PRIVATE demi-learning)
endif()
